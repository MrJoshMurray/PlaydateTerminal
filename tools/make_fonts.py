#!/usr/bin/env python3
"""Generate src/fonts.h from the public domain sources in fonts/.

Glyphs are stored one uint16 per pixel row, left-aligned (bit 15 = leftmost).
Terminal fonts are indexed by CP437 code. Line-drawing and block characters are
drawn to fill the whole cell so that neighbouring cells join up.
"""
import pathlib
import unicodedata

ROOT = pathlib.Path(__file__).resolve().parent.parent

LOW = ("\0☺☻♥♦♣♠•◘○◙♂♀♪♫☼►◄↕‼¶§▬↨↑↓→←∟↔▲▼")
CP437 = [LOW[i] if i < 32 else ("⌂" if i == 127 else bytes([i]).decode("cp437")) for i in range(256)]
CP437[0] = " "

# (up, right, down, left): 0 none, 1 single, 2 double, for 0xB3..0xDA
LINES = """1010 1011 1012 2021 0021 0012 2022 2020 0022 2002 2001 1002 0011 1100 1101
0111 1110 0101 1111 1210 2120 2200 0220 2202 0222 2220 0202 2222 1202 2101
0212 0121 2100 1200 0210 0120 2121 1212 1001 0110""".split()


def read_bdf(path):
    glyphs, code, box, rows = {}, None, None, None
    for line in path.read_text(encoding="latin1").splitlines():
        word = line.split()
        if not word:
            continue
        if word[0] == "FONT_ASCENT":
            ascent = int(word[1])
        elif word[0] == "ENCODING":
            code = int(word[1])
        elif word[0] == "BBX":
            box = [int(v) for v in word[1:5]]
        elif word[0] == "BITMAP":
            rows = []
        elif word[0] == "ENDCHAR":
            w, h, xoff, yoff = box
            top = ascent - (yoff + h)
            glyphs[code] = {top + i: r >> xoff for i, r in enumerate(rows)}
            rows = None
        elif rows is not None:
            rows.append(int(line, 16) << (16 - 4 * len(line.strip())))
    return glyphs


def line_glyph(spec, w, h):
    up, right, down, left = (int(c) for c in spec)
    cx, cy = w // 2, h // 2
    px = set()
    vert, horiz = max(up, down), max(left, right)
    # How far each arm reaches past the centre so that corners close neatly.
    ry, rx = (1 if horiz == 2 else 0), (1 if vert == 2 else 0)

    def arm(weight, along, vertical):
        for off in ([0] if weight == 1 else [-1, 1]):
            for a in along:
                px.add((cx + off, a) if vertical else (a, cy + off))

    if up:
        arm(up, range(0, cy + ry + 1), True)
    if down:
        arm(down, range(cy - ry, h), True)
    if left:
        arm(left, range(0, cx + rx + 1), False)
    if right:
        arm(right, range(cx - rx, w), False)
    # Hollow out the middle of double junctions.
    if vert == 2 and horiz == 2:
        px.discard((cx, cy))
        if up:
            px.discard((cx, cy - 1))
        if down:
            px.discard((cx, cy + 1))
        if left:
            px.discard((cx - 1, cy))
        if right:
            px.discard((cx + 1, cy))
    return [sum(0x8000 >> x for x in range(w) if (x, y) in px) for y in range(h)]


def block_glyph(code, w, h):
    tests = {
        0xB0: lambda x, y: (x + 2 * y) % 4 == 0,
        0xB1: lambda x, y: (x + y) % 2 == 0,
        0xB2: lambda x, y: (x + 2 * y) % 4 != 0,
        0xDB: lambda x, y: True,
        0xDC: lambda x, y: y >= h // 2,
        0xDD: lambda x, y: x < w // 2,
        0xDE: lambda x, y: x >= w // 2,
        0xDF: lambda x, y: y < h // 2,
    }
    t = tests[code]
    return [sum(0x8000 >> x for x in range(w) if t(x, y)) for y in range(h)]


def terminal_font(paths, w, h, top):
    fonts = [read_bdf(ROOT / "fonts" / p) for p in paths]
    out, missing = [], []
    for code in range(256):
        if 0xB3 <= code <= 0xDA:
            out.append(line_glyph(LINES[code - 0xB3], w, h))
        elif 0xB0 <= code <= 0xB2 or 0xDB <= code <= 0xDF:
            out.append(block_glyph(code, w, h))
        else:
            g = next((f[ord(CP437[code])] for f in fonts if ord(CP437[code]) in f), None)
            if g is None:
                missing.append(code)
                g = {}
            out.append([g.get(y - top, 0) & 0xFFFF for y in range(h)])
    print(paths[0], "missing CP437 codes:", [hex(m) for m in missing])
    return out


def viewdata_font():
    """96 characters, 0x20..0x7F, 10x10 cells, using the UK Viewdata set."""
    uk = {0x23: "£", 0x5B: "←", 0x5C: "½", 0x5D: "→", 0x5E: "↑", 0x5F: "#",
          0x60: "─", 0x7B: "¼", 0x7C: "‖", 0x7D: "¾", 0x7E: "÷", 0x7F: "█"}
    glyphs = {}
    for line in (ROOT / "fonts/unscii-8.hex").read_text().splitlines():
        code, data = line.split(":")
        if len(data) == 16:
            glyphs[int(code, 16)] = [int(data[i:i + 2], 16) for i in range(0, 16, 2)]
    glyphs[ord("‖")] = [0x66] * 7 + [0]
    out = []
    for code in range(0x20, 0x80):
        ch = uk.get(code, chr(code))
        rows = glyphs.get(ord(ch))
        if rows is None:
            print("viewdata missing", hex(code), ch)
            rows = [0] * 8
        out.append([0] + [r << 7 for r in rows] + [0])
    return out


def emit(name, glyphs, h):
    body = ",\n".join("    {" + ",".join(f"0x{r:04X}" for r in g) + "}" for g in glyphs)
    return f"static const uint16_t {name}[{len(glyphs)}][{h}] = {{\n{body}\n}};\n"


def main():
    pairs = sorted((ord(c), i) for i, c in enumerate(CP437) if i >= 128 or 0 < i < 32 or i == 127)
    extra = {"‘": "'", "’": "'", "“": '"', "”": '"', "–": "-", "—": "-", "…": ".", "●": "•",
             "╭": "┌", "╮": "┐", "╯": "┘", "╰": "└", "━": "─", "┃": "│", "©": "c", "®": "r",
             "¦": "|", "¨": '"', "¯": "-", "\u00AD": "-", "´": "'", "¸": ",", "¹": "1", "³": "3", "×": "x",
             "Ø": "O", "ø": "o", "Ð": "D", "ð": "d", "Þ": "P", "þ": "p", "Ł": "L", "ł": "l", "Đ": "D",
             "đ": "d", "ı": "i", "Œ": "O", "œ": "o", "€": "E", "™": "t", "‹": "<", "›": ">", "‚": ",",
             "„": '"', "‐": "-", "‑": "-", "−": "-", "█": "█"}
    # Accented letters that CP437 lacks lose their accents.
    for u in range(0xA0, 0x180):
        base = unicodedata.normalize("NFD", chr(u))[0]
        if base != chr(u) and ord(base) < 127:
            extra.setdefault(chr(u), base)
    index = {c: i for i, c in enumerate(CP437)}
    exact = {u for u, _ in pairs}
    pairs = [(u, c, 0) for u, c in pairs]
    pairs = sorted(pairs + [(ord(k), index[v], 1) for k, v in extra.items() if ord(k) not in exact])
    text = "// Generated by tools/make_fonts.py. Do not edit.\n#ifndef FONTS_H\n#define FONTS_H\n#include <stdint.h>\n\n"
    small = terminal_font(["5x8.bdf"], 5, 10, 1)
    # The original full stop is a little diamond that reads as a plus sign here.
    small[ord(".")] = [0x6000 if y in (6, 7) else 0 for y in range(10)]
    text += emit("font_small", small, 10)
    text += emit("font_large", terminal_font(["8x13.bdf"], 8, 13, 0), 13)
    text += emit("font_large_bold", terminal_font(["8x13B.bdf", "8x13.bdf"], 8, 13, 0), 13)
    text += emit("font_viewdata", viewdata_font(), 10)
    text += "\n#endif\n"
    (ROOT / "src/fonts.h").write_text(text)
    table = "// Generated by tools/make_fonts.py. Do not edit.\n#ifndef CP437_H\n#define CP437_H\n#include <stdint.h>\n\n"
    table += "// Unicode to CP437, sorted by code point. `approx` marks lookalikes.\nstatic const struct { uint16_t uni; uint8_t cp, approx; } cp437_map[] = {\n"
    table += "".join(f"    {{0x{u:04X}, 0x{c:02X}, {a}}},\n" for u, c, a in pairs) + "};\n\n#endif\n"
    (ROOT / "src/cp437.h").write_text(table)


if __name__ == "__main__":
    main()

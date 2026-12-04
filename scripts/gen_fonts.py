#!/usr/bin/env python3
# RadioPS5 - anti-aliased proportional font atlas generator.
# Rasterizes DejaVu Sans (Bitstream Vera license, free to embed) at several
# sizes into 8-bit coverage atlases for ASCII + Latin-1 and emits
# src/fonts_aa.h. Run on the build host; the header is committed so the PS5
# build needs no Pillow. SPDX-License-Identifier: GPL-3.0-or-later
from PIL import Image, ImageFont, ImageDraw

FONTS = [
    # name, file, px
    ("Small", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 15),
    ("Body", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 19),
    ("Bold", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", 19),
    ("Title", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", 26),
    ("Big", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 34),
    ("Huge", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", 54),
]
CODES = list(range(32, 127)) + list(range(160, 256))


def build(name, path, px):
    font = ImageFont.truetype(path, px)
    ascent, descent = font.getmetrics()
    line_h = ascent + descent
    glyphs = []
    atlas_rows = []  # list of (bytes per glyph)
    data = bytearray()
    for code in CODES:
        ch = chr(code)
        bbox = font.getbbox(ch)  # relative to origin at top-left of line
        adv = int(round(font.getlength(ch)))
        if bbox is None or bbox[2] <= bbox[0] or bbox[3] <= bbox[1]:
            glyphs.append((len(data), 0, 0, 0, 0, adv))
            continue
        x0, y0, x1, y1 = bbox
        w, h = x1 - x0, y1 - y0
        img = Image.new("L", (w, h), 0)
        ImageDraw.Draw(img).text((-x0, -y0), ch, fill=255, font=font)
        off = len(data)
        data.extend(img.tobytes())
        glyphs.append((off, w, h, x0, y0, adv))
    return ascent, line_h, glyphs, data


def main():
    out = []
    out.append("/* RadioPS5 - generated anti-aliased fonts (DejaVu Sans).")
    out.append(" * Produced by scripts/gen_fonts.py. Do not edit by hand.")
    out.append(" * DejaVu fonts: Bitstream Vera license (see NOTICE.md). */")
    out.append("#pragma once")
    out.append("#include <cstdint>")
    out.append("namespace rps {")
    out.append("struct AaGlyph { std::uint32_t off; std::uint8_t w, h; std::int8_t x, y; std::uint8_t adv; };")
    out.append("struct AaFont { int ascent; int line_h; const AaGlyph *glyphs; const std::uint8_t *bits; };")
    names = []
    for name, path, px in FONTS:
        ascent, line_h, glyphs, data = build(name, path, px)
        names.append(name)
        out.append(f"inline constexpr AaGlyph kGlyphs{name}[] = {{")
        out.append(",".join(f"{{{o},{w},{h},{x},{y},{a}}}" for (o, w, h, x, y, a) in glyphs))
        out.append("};")
        out.append(f"inline constexpr std::uint8_t kBits{name}[] = {{")
        for i in range(0, len(data), 64):
            out.append(",".join(str(b) for b in data[i:i + 64]) + ",")
        out.append("0};")
        out.append(f"inline constexpr AaFont kFont{name} = {{{ascent}, {line_h}, kGlyphs{name}, kBits{name}}};")
    out.append("// Maps a code point to a glyph index, or -1.")
    out.append("inline int aa_glyph_index(unsigned cp) { if (cp >= 32 && cp < 127) return int(cp - 32);"
               " if (cp >= 160 && cp < 256) return int(cp - 160 + 95); return -1; }")
    out.append("} // namespace rps")
    with open("src/fonts_aa.h", "w", encoding="utf-8") as f:
        f.write("\n".join(out) + "\n")
    print("wrote src/fonts_aa.h:", ", ".join(names))


if __name__ == "__main__":
    main()

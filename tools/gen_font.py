#!/usr/bin/env python3
"""Gera runtime/font_data.h a partir da Nunito (OFL). Só é preciso rodar ao mudar a fonte."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
TTF = ROOT / "third_party" / "nunito" / "Nunito.ttf"
SIZES = [("FONT_SMALL", 20, "Bold"), ("FONT_BODY", 26, "Bold"), ("FONT_TITLE", 42, "ExtraBold")]
CHARS = [chr(c) for c in range(32, 127)] + list("é×’‘…")

out = ["/* Gerado por tools/gen_font.py a partir da Nunito (SIL OFL 1.1). */", "#include <stdint.h>",
       "typedef struct { uint32_t code; uint32_t offset; uint8_t w, h; int8_t x, y; uint8_t advance; } FontGlyph;",
       "typedef struct { const FontGlyph *glyphs; const uint8_t *alpha; unsigned count; int ascent, line; } FontFace;",
       f"#define FONT_GLYPHS {len(CHARS)}"]
for name, size, weight in SIZES:
    font = ImageFont.truetype(str(TTF), size)
    font.set_variation_by_name(weight)
    asc, desc = font.getmetrics()
    glyphs, data = [], bytearray()
    for ch in CHARS:
        box = font.getbbox(ch)
        w, h = max(0, box[2] - box[0]), max(0, box[3] - box[1])
        img = Image.new("L", (max(w, 1), max(h, 1)), 0)
        ImageDraw.Draw(img).text((-box[0], -box[1]), ch, font=font, fill=255)
        glyphs.append(f"{{{ord(ch)},{len(data)},{w},{h},{box[0]},{box[1]},{round(font.getlength(ch))}}}")
        if w and h:
            data += img.tobytes()
    low = name.lower()
    out.append(f"static const uint8_t {low}_alpha[] = {{")
    out += [",".join(map(str, data[i:i + 32])) + "," for i in range(0, len(data), 32)]
    out.append("};")
    out.append(f"static const FontGlyph {low}_glyphs[] = {{{','.join(glyphs)}}};")
    out.append(f"static const FontFace {name} = {{{low}_glyphs, {low}_alpha, FONT_GLYPHS, {asc}, {asc + desc}}};")
(ROOT / "runtime" / "font_data.h").write_text("\n".join(out) + "\n")

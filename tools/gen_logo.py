#!/usr/bin/env python3
"""Generates src/ui/logo_data.h from the source PNGs (4-bit indexed RLE, RGB565 palette)."""
from PIL import Image
import pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
ATT = ROOT / ".cloud-attachments"
BG = (0x00, 0x00, 0x00)
FAV = ATT / "b0b685c72156df53629a648e305de422eccff5f2851ac94927d2b989f045a182.png"
LOGO = ATT / "62e4708d1371a91f9552d35b1e4901b24135636f8b956705debf276dbd7b8b39.png"


def rgb565(r, g, b):
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def build(path, width, name):
    im = Image.open(path).convert("RGBA")
    im = im.crop(im.getchannel("A").getbbox())
    w, h = im.size
    height = round(h * width / w)
    im = im.resize((width, height), Image.LANCZOS)
    alpha = im.getchannel("A")
    comp = Image.new("RGB", (width, height), BG)
    comp.paste(im, (0, 0), im)
    q = comp.quantize(colors=15, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    qpal = q.getpalette()[:45]
    qi = list(q.getdata())
    ai = list(alpha.getdata())

    idx = [0 if ai[i] < 20 else qi[i] + 1 for i in range(width * height)]

    # RLE: (count, index) pairs, count 1..255, terminated by 0
    rle = []
    i = 0
    n = len(idx)
    while i < n:
        v = idx[i]
        c = 1
        while i + c < n and idx[i + c] == v and c < 255:
            c += 1
        rle += [c, v]
        i += c
    rle.append(0)

    pal = [rgb565(*BG)] + [rgb565(qpal[3 * k], qpal[3 * k + 1], qpal[3 * k + 2]) for k in range(15)]
    return name, width, height, pal, rle


def carray(ctype, name, vals, per_line):
    lines = []
    for i in range(0, len(vals), per_line):
        lines.append("    " + ", ".join(f"0x{v:04x}" if ctype == "uint16_t" else f"0x{v:02x}" for v in vals[i:i + per_line]) + ",")
    return f"static const {ctype} {name}[] = {{\n" + "\n".join(lines) + "\n};\n"


def main():
    out = ["// LLM5 - generated logo bitmaps (4-bit RLE, RGB565 palettes). See tools/gen_logo.py\n",
           "#pragma once\n#include <stdint.h>\n\nnamespace llm5 {\n\n"]
    for path, width, name in [(LOGO, 208, "LOGO"), (FAV, 20, "FAV")]:
        n, w, h, pal, rle = build(path, width, name)
        out.append(f"constexpr int {n}_W = {w};\nconstexpr int {n}_H = {h};\n")
        out.append(carray("uint16_t", f"{n}_PAL", pal, 8))
        out.append(carray("uint8_t", f"{n}_RLE", rle, 16))
        out.append(f"constexpr int {n}_RLE_LEN = {len(rle)};\n\n")
        print(f"{n}: {w}x{h}, palette {len(pal)}, rle {len(rle)} bytes")
    out.append("}  // namespace llm5\n")
    (ROOT / "src/ui/logo_data.h").write_text("\n".join(out))


if __name__ == "__main__":
    main()

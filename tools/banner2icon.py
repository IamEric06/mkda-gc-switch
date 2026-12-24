#!/usr/bin/env python3
# Makes the 256x256 icon from the banner that is already on your disc (files/opening.bnr).
# usage: python3 tools/banner2icon.py /path/to/extracted/disc/files/opening.bnr work/icon.jpg
import struct, sys
from PIL import Image

def decode(path):
    d = open(path, "rb").read()
    if d[:4] != b"BNR1":
        raise SystemExit("not a GameCube banner file")
    W, H = 96, 32
    img = Image.new("RGBA", (W, H))
    px = img.load()
    p = 0x20
    for ty in range(0, H, 4):
        for tx in range(0, W, 4):
            for y in range(4):
                for x in range(4):
                    v = struct.unpack_from(">H", d, p)[0]; p += 2
                    if v & 0x8000:  # RGB555, opaque
                        r, g, b = ((v >> 10) & 31) * 255 // 31, ((v >> 5) & 31) * 255 // 31, (v & 31) * 255 // 31
                        a = 255
                    else:           # ARGB3444
                        a = ((v >> 12) & 7) * 255 // 7
                        r, g, b = ((v >> 8) & 15) * 17, ((v >> 4) & 15) * 17, (v & 15) * 17
                    px[tx + x, ty + y] = (r, g, b, a)
    return img

img = decode(sys.argv[1])
bg = Image.new("RGB", (256, 256), (0, 0, 0))
w = 256; h = round(256 * 32 / 96)
logo = img.resize((w, h), Image.LANCZOS)
bg.paste(logo, (0, (256 - h) // 2), logo)
bg.save(sys.argv[2], quality=95)
print("icon written:", sys.argv[2])

#!/usr/bin/env python3
"""PPM (P6) -> PNG, с увеличением для читаемости: ppm2png.py in.ppm out.png [scale]"""
import sys
from PIL import Image
img = Image.open(sys.argv[1])
scale = int(sys.argv[3]) if len(sys.argv) > 3 else 2
if scale > 1:
    img = img.resize((img.width * scale, img.height * scale), Image.NEAREST)
img.save(sys.argv[2])

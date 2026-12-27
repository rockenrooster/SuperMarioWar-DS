"""Puts test pictures next to each other: sheet.py out.png in1.bmp in2.bmp ..."""
import sys
from PIL import Image
ims = [Image.open(p).convert("RGB") for p in sys.argv[2:]]
cols = min(len(ims), 3)
w, h = ims[0].size
s = Image.new("RGB", (cols * w, (len(ims) + cols - 1) // cols * h))
for i, im in enumerate(ims):
    s.paste(im, (i % cols * w, i // cols * h))
s.save(sys.argv[1])

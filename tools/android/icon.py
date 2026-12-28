"""The launcher icon from the original's pictures: android/app/src/main/res/mipmap-*.   python tools/android/icon.py"""
from pathlib import Path
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
GFX = ROOT / "smw-upstream/data/gfx"
RES = ROOT / "android/app/src/main/res"


def clear(im):
    a = np.array(im.convert("RGBA"))
    a[(a[..., :3] == (255, 0, 255)).all(-1)] = 0
    return Image.fromarray(a)


mario = clear(Image.open(next(GFX.glob("skins/*_Mario.png")) if list(GFX.glob("skins/*_Mario.png")) else GFX / "skins/0smw_00Mario.png")).crop((0, 0, 32, 32))
front = Image.new("RGBA", (108, 108))                  # the middle 66 of 108 are always seen
big = mario.resize((64, 64), Image.NEAREST)
front.alpha_composite(big, (22, 21))
back = Image.open(GFX / "packs/Classic/menu/menu_background.png").convert("RGB")
back = back.crop((200, 180, 440, 420)).resize((108, 108), Image.LANCZOS)
for name, scale in (("mdpi", 1), ("hdpi", 1.5), ("xhdpi", 2), ("xxhdpi", 3), ("xxxhdpi", 4)):
    d = RES / f"mipmap-{name}"
    d.mkdir(parents=True, exist_ok=True)
    n = int(108 * scale)
    front.resize((n, n), Image.NEAREST).save(d / "ic_front.png")
    back.resize((n, n), Image.LANCZOS).save(d / "ic_back.png")

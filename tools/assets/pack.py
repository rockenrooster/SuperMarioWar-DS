"""Builds the data pack: builds/nitro/data.pak for the ROM, builds/data for the PC tests.

Input: the original game's data folder. Pictures become DS textures at the size the DS
shows them (640x480 -> 256x192), every map's layers become finished pictures, music and
sounds become IMA ADPCM; maps, worlds, tours and lists are taken as they are.
Needs Python 3 with Pillow, numpy and lz4, ffmpeg, and for the maps the PC build of the
game (make -C tests/host).

    python tools/assets/pack.py            everything
    python tools/assets/pack.py --raw      the raw pictures for the PC build, and a pack
                                           without maps and sound: enough to run it
    python tools/assets/pack.py --android  the pack of the Android version: the original's own
                                           pictures and music
Unchanged parts come from builds/data/cache.
"""
import hashlib, io, math, os, pickle, re, struct, subprocess, sys, zlib
from concurrent.futures import ProcessPoolExecutor, ThreadPoolExecutor
from pathlib import Path
import lz4.block
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "smw-upstream" / "data"
OUT = ROOT / "builds" / "data"
CACHE = OUT / "cache"
EXE = ROOT / "builds" / "host" / "smw.exe"
# The cache is forgotten when the converter or the code that draws the maps changes.
VERSION = hashlib.sha256(b"".join((ROOT / f).read_bytes() for f in (
    "tools/assets/pack.py", "src/host/Bake.cpp", "src/host/Host.cpp", "src/plat/Draw.cpp", "game/common/map.cpp",
    "game/common/movingplatform.cpp", "game/common/TilesetManager.cpp"))).hexdigest()
KEY = np.array((255, 0, 255))

SKIP_DIRS = ("gfx/docs", "gfx/leveleditor", "maps/screenshots", "maps/cache", "screenshots", "scripts")
KEEP_LEVELEDITOR = ("leveleditor_platformstarttile.png", "leveleditor_selectedtile.png", "leveleditor_platform_path.png")

# Size of the frames in each sheet, as the game cuts them; 0: the whole width or height.
# Everything else: 32 x 32 if the sheet divides by it, else one piece.
CELLS = {
    "awards/killsinrow": (16, 16), "awards/killsinrownumbers": (16, 16), "awards/souls": (16, 16),
    "eyecandy/abovearrows": (32, 26), "eyecandy/bobombsmoke": (16, 16), "eyecandy/bonus": (16, 16),
    "eyecandy/brokenblueblock": (16, 16), "eyecandy/brokenflipblock": (16, 16), "eyecandy/brokengrayblock": (16, 16),
    "eyecandy/brokenyellowblock": (16, 16), "eyecandy/explosion": (192, 128), "eyecandy/extralife": (38, 16),
    "eyecandy/frictionsmoke": (16, 16), "eyecandy/icecube": (16, 16), "eyecandy/leaves": (16, 16), "eyecandy/poof": (48, 48),
    "eyecandy/shellbounce": (42, 40), "eyecandy/sledgebrothersdead": (48, 64), "eyecandy/snow": (16, 16),
    "eyecandy/supersmash": (0, 0), "eyecandy/tail": (22, 26), "eyecandy/wings": (26, 32), "eyecandy/fireworks": (64, 64),
    "eyecandy/fish": (0, 44), "eyecandy/overlayholes": (0, 0),
    "fonts/race": (16, 16), "fonts/score": (16, 16),
    "hazards/fireball": (18, 18), "hazards/fireball_preview": (9, 9), "hazards/rotodisc_preview": (16, 16),
    "hazards/flame_preview": (16, 16), "hazards/pirhanaplant_preview": (16, 16), "hazards/bulletbill_preview": (16, 16),
    "menu/menu_boxed_numbers": (16, 16), "menu/menu_match_select": (320, 240), "menu/menu_mode_small": (16, 16),
    "menu/menu_plain_field": (0, 32), "menu/menu_selectfield": (0, 32), "menu/menu_selectfield_disabled": (0, 32),
    "menu/menu_mapitems_preview": (16, 16), "menu/menu_warp_preview": (16, 16), "menu/menu_map_flags": (16, 16),
    "menu/score_cards": (16, 16), "menu/score_coins": (16, 16), "menu/menu_vertical_arrows": (20, 20),
    "menu/game_countdown_numbers": (0, 0), "menu/menu_dialog": (0, 0), "menu/player_select_ready": (0, 0),
    "menu/menu_player_select": (0, 0), "menu/tournament_powerup_splash": (0, 0), "menu/dialog": (0, 0), "menu/menu_version": (0, 0),
    "menu/tour_markers": (16, 16), "awards/award": (0, 0),
    "modeobjects/flagbases": (48, 48), "modeobjects/ownedtags": (48, 48), "modeobjects/jail": (44, 44),
    "modeobjects/koopa": (32, 54), "modeobjects/redkoopa": (32, 54), "modeobjects/parakoopa": (32, 54),
    "modeobjects/redparakoopa": (32, 54), "modeobjects/paragoomba": (40, 48), "modeobjects/podobo": (28, 32),
    "modeobjects/racegoal": (68, 54), "modeobjects/sledgebrothers": (48, 64), "modeobjects/thwomp": (48, 64),
    "modeobjects/yoshi": (52, 56), "modeobjects/bowserfire": (54, 32),
    "powerups/small": (16, 16), "projectiles/bomb": (28, 38), "projectiles/fireball": (18, 18), "projectiles/hammer": (28, 28),
    "projectiles/statue": (32, 58), "tilesets/blocks_preview": (16, 16),
    "world/world_bonushouse": (0, 64), "world/world_item_popup": (0, 0), "world/world_powerupssmall": (16, 16),
}


# DS pixels for each of the original's, where that is not 640x480 -> 256x192 (0.4): pictures
# that the port shows bigger than the original did.
ZOOM = {
    "menu/player_select_background": 256 / 416, "menu/menu_boxed_numbers": 1, "menu/menu_mode_large": 0.5,
}
# In a match with one person on the console the view is closer: these exist a second time at
# half size (IMAGE_NEAR), and so do the characters and the arenas.
NEAR = re.compile(r"gfx/packs/[^/]+/(awards|blocks|eyecandy|hazards|modeobjects|powerups|projectiles|tilesets/blocks)")
WORLD_ZOOM = 0.5                                       # the world map: 16-pixel tiles, not all of it in view


def zoom(rel):
    m = re.match(r"gfx/packs/[^/]+/(.*)\.png", rel)
    name = m[1] if m else ""
    if "_preview" in name or name.startswith("world/preview/"):
        return 0.8                                     # half size pictures that fill the screen now
    if name.startswith("world/"):
        return WORLD_ZOOM
    return ZOOM.get(name, 0.4)


def wanted(rel):
    if rel.startswith("gfx/leveleditor/"):
        return rel.rsplit("/", 1)[1] in KEEP_LEVELEDITOR
    return not rel.startswith(SKIP_DIRS) and not rel.lower().endswith(("readme.txt", ".md"))


def cached(name, inputs, make):
    """make() unless the cache has the result for the same inputs."""
    h = hashlib.sha256(VERSION.encode())
    for i in inputs:
        h.update(i if isinstance(i, bytes) else str(i).encode())
    f = CACHE / f"{name}-{h.hexdigest()[:24]}"
    if f.exists():
        return pickle.loads(f.read_bytes())
    r = make()
    CACHE.mkdir(parents=True, exist_ok=True)
    f.write_bytes(pickle.dumps(r))
    return r


# --- Pictures -------------------------------------------------------------------

def rgba(path):
    """Pixels as the original sees them: magenta is transparent, in fonts the colour of the corner."""
    a = np.array(Image.open(path).convert("RGBA"))
    if "font" in Path(path).name:
        a[(a[..., :3] == a[1, 0, :3]).all(-1)] = 0
    a[(a[..., :3] == KEY).all(-1)] = 0
    a[a[..., 3] < 128] = 0
    return a


def scale(a, w, h):
    """Resamples RGBA with premultiplied alpha; the result is opaque or transparent."""
    if a.shape[1] == w and a.shape[0] == h:
        return a.copy()
    im = Image.fromarray(a, "RGBA").convert("RGBa").resize((w, h), Image.LANCZOS)
    out = np.array(im.convert("RGBA"))
    solid = out[..., 3] >= 112
    out[~solid] = 0
    out[..., 3] = np.where(solid, 255, 0)
    return out


def c15(rgb):
    v = (np.asarray(rgb).astype(int) * 31 + 127) // 255
    return (v[..., 0] | v[..., 1] << 5 | v[..., 2] << 10).astype(np.uint16)


def quantise(px, limit):
    """Colours for N x 3 pixels: palette (n x 3) and an index for each."""
    if len(px) == 0:
        return np.zeros((0, 3), np.uint8), np.zeros(0, int)
    five = (px.astype(int) * 31 + 127) // 255
    uniq, inv = np.unique(five[:, 0] << 10 | five[:, 1] << 5 | five[:, 2], return_inverse=True)
    if len(uniq) <= limit:
        p = np.stack([uniq >> 10, uniq >> 5 & 31, uniq & 31], 1)
        return ((p * 255 + 15) // 31).astype(np.uint8), inv.reshape(-1)
    im = Image.fromarray(px.reshape(1, -1, 3).astype(np.uint8), "RGB")
    q = im.quantize(limit, method=Image.Quantize.MEDIANCUT, kmeans=3, dither=Image.Dither.NONE)
    idx = np.array(q).reshape(-1)
    pal = np.array(q.getpalette()[:limit * 3], np.uint8).reshape(-1, 3)
    return pal, idx


def error(px, pal, idx):
    return 0.0 if len(px) == 0 else math.sqrt(((px.astype(float) - pal[idx]) ** 2).sum(1).mean())


def indexed(cells, limit):
    """One palette for a list of RGBA pictures; index 0 is transparent."""
    flat = np.concatenate([c.reshape(-1, 4) for c in cells])
    solid = flat[:, 3] > 0
    pal, idx = quantise(flat[solid][:, :3], limit)
    out = np.zeros(len(flat), np.uint8)
    out[solid] = idx + 1
    res, at = [], 0
    for c in cells:
        n = c.shape[0] * c.shape[1]
        res.append(out[at:at + n].reshape(c.shape[:2])); at += n
    return pal, res, error(flat[solid][:, :3], pal, idx)


def palette_bytes(pal, size):
    v = np.zeros(size, np.uint16)
    v[1:1 + len(pal)] = c15(pal)
    return v.tobytes()


def layout(n, w, h):
    """The texture (power of two sizes) that wastes least for n cells of w x h."""
    best = None
    for s in range(8):
        per = min(n, (8 << s) // w)
        if per < 1:
            continue
        rows = -(-n // per) * h
        if rows <= 1024:
            size = (8 << s) * rows
            if best is None or size < best[0]:
                best = (size, s, per, rows)
    _, s, per, rows = best
    t = next(t for t in range(8) if 8 << t >= rows)
    return s, t, per, rows


def texture(cells, fmt, s, per, rows):
    """Cells of palette indices -> texture bytes."""
    h, w = cells[0].shape
    t = np.zeros((rows, 8 << s), np.uint8)
    for i, c in enumerate(cells):
        t[i // per * h:i // per * h + h, i % per * w:i % per * w + w] = c
    return (t[:, ::2] | t[:, 1::2] << 4).tobytes() if fmt == 3 else t.tobytes()


def pack_cells(cells, allow256=True):
    """RGBA cells of one size -> (format, palettes, palette bytes, texture bytes, s, t, per, rows)."""
    h, w = cells[0].shape[:2]
    s, t, per, rows = layout(len(cells), w, h)
    pal, idx, err = indexed(cells, 15)
    pals = [palette_bytes(pal, 16)]
    fmt = 3
    if err > 4 and len(cells) > 1:                     # a palette for each cell
        own = [indexed([c], 15) for c in cells]
        worst = max(o[2] for o in own)
        if worst < 8 or len(cells) > 8:
            pals, idx, err = [palette_bytes(o[0], 16) for o in own], [o[1][0] for o in own], worst
    if err > 8 and allow256:
        fmt = 4
        pal, idx, err = indexed(cells, 255)
        pals = [palette_bytes(pal, 256)]
        if err > 8 and len(cells) <= 8 and w * h > 4000:   # big pictures, not animations
            own = [indexed([c], 255) for c in cells]
            pals, idx = [palette_bytes(o[0], 256) for o in own], [o[1][0] for o in own]
    return fmt, len(pals), b"".join(pals), texture(idx, fmt, s, per, rows), s, t, per, rows


def descriptor(ident, w, h, cw, ch, tw, th, per, columns, s, t, fmt, flags, pals, rows, solid=0):
    return struct.pack("<7H6B2HII", ident, w, h, cw, ch, tw, th, per, columns, s, t, fmt, flags, pals, rows, solid, 0)


def cell_size(rel, w, h):
    m = re.match(r"gfx/packs/[^/]+/(.*)\.png", rel)
    name = m[1] if m else ""
    if name in CELLS:
        cw, ch = CELLS[name]
    elif name.startswith("world/preview/"):
        cw, ch = 16, 16
    elif w % 32 == 0 and h % 32 == 0:
        cw, ch = 32, 32
    else:
        cw, ch = 0, 0
    cw, ch = cw or w, ch or h
    assert -(-w // cw) < 256, rel
    return cw, ch


def backdrop(ident, im):
    """A picture that fills the screen: 640 x 480 for the game, a bitmap on the DS."""
    px = np.array(im.resize((256, 192), Image.LANCZOS))
    pal, idx = quantise(px.reshape(-1, 3), 255)
    return descriptor(ident, 640, 480, 640, 480, 256, 192, 1, 1, 5, 5, 4, 1, 1, 192) + palette_bytes(pal, 256) + (idx + 1).astype(np.uint8).tobytes()


def match_picture(path, n):
    """menu_match_select.png holds one picture for each kind of match."""
    return Image.open(path).convert("RGB").crop((0, n * 240, 320, n * 240 + 240)).resize((640, 480), Image.LANCZOS)


def convert_picture(job):
    """One picture file -> the pack entry (plat::Image, palettes, texture)."""
    ident, rel, path = job
    if "#" in rel:                                     # a part of a picture that fills the screen
        return backdrop(ident, match_picture(path, int(rel[-5])))
    a = rgba(path)
    h, w = a.shape[:2]
    cw, ch = cell_size(rel, w, h)
    if "/backgrounds/" in rel or "_thumbnail" in rel or "/thumbnail/" in rel or ("/tilesets/" in rel and "blocks" not in rel):
        # Only ever seen inside of finished map pictures
        return descriptor(ident, w, h, 32, 32, 13, 13, 1, max(1, min(255, w // 32)), 0, 0, 0, 0, 0, 0)
    if (a == a[0, 0]).all():
        r, g, b = (int(v) for v in a[0, 0][:3])
        return descriptor(ident, w, h, w, h, 1, 1, 1, 1, 0, 0, 0, 2, 0, 0, r << 16 | g << 8 | b)
    if rel.endswith("menu/menu_background.png"):
        return backdrop(ident, Image.open(path).convert("RGB"))
    if "font" in Path(path).name:
        return convert_font(ident, path)
    columns, lines = -(-w // cw), -(-h // ch)
    def sheet(z, flags):
        tw, th = math.ceil(cw * z - 1e-9), math.ceil(ch * z - 1e-9)
        cells = []
        for y in range(lines):
            for x in range(columns):
                c = np.zeros((ch, cw, 4), np.uint8)
                part = a[y * ch:(y + 1) * ch, x * cw:(x + 1) * cw]
                c[:part.shape[0], :part.shape[1]] = part
                cells.append(scale(c, tw, th))
        # World map tiles: 15 colours for each, or they would not all fit into the video memory
        fmt, pals, pal, tex, s, t, per, rows = pack_cells(cells, not ("/world/" in rel and cw <= 32 and len(cells) > 8))
        return descriptor(ident, w, h, cw, ch, tw, th, per, columns, s, t, fmt, flags, pals, rows) + pal + tex

    z = zoom(rel)
    if z != 0.4 or not NEAR.match(rel):
        return sheet(z, 0)
    far = sheet(z, 8)
    return far + b"\0" * (-len(far) % 4) + sheet(0.5, 0)


def glyphs(path):
    """The first row marks the letters' places in magenta (gfxFont.cpp)."""
    row = np.array(Image.open(path).convert("RGB"))[0]
    mark = (row == KEY).all(1)
    out, x = [], 0
    while x < len(mark) and not mark[x]: x += 1
    while x < len(mark):
        while x < len(mark) and mark[x]: x += 1
        if x >= len(mark): break
        start = x
        while x < len(mark) and not mark[x]: x += 1
        out.append((start, x - start))
    return out


def plain_one(c):
    """The large font's 1 has a hook like a 2, which at this size reads as one: a plain 1 in its colours."""
    solid = c[..., 3] > 0
    top, bottom = np.nonzero(solid.any(1))[0][[0, -1]]
    outline = min({tuple(int(k) for k in p) for p in c[solid]}, key=sum)
    fill = np.zeros((c.shape[0], 9), bool)
    fill[top + 1:bottom, 4:6] = True                   # the stem, a short nose, the foot
    fill[top + 2:top + 4, 2:4] = True
    fill[bottom - 2:bottom, 2:8] = True
    out = np.zeros((c.shape[0], 9, 4), np.uint8)
    around = np.zeros_like(fill)
    for dy in (-1, 0, 1):
        for dx in (-1, 0, 1):
            around |= np.roll(np.roll(fill, dy, 0), dx, 1)
    out[around] = outline
    for y in range(top, bottom + 1):
        inner = [tuple(int(k) for k in p) for p in c[y][solid[y]] if tuple(int(k) for k in p) != outline]
        if inner:
            out[y, fill[y]] = max(set(inner), key=inner.count)
    return out


def letters(path):
    """The letters without the empty columns around them, as RGBA; the last row of a sheet may be empty."""
    a = rgba(path)[1:]
    out = []
    for x, w in glyphs(path):
        c = a[:, x:x + w]
        if "font_large" in Path(path).name and len(out) == ord("1") - 33:
            c = plain_one(c)
        used = np.nonzero(c[..., 3].any(0))[0]
        out.append(c[:, used[0]:used[-1] + 1] if len(used) else c[:, :1])
    return out


def letter_cells(path):
    """Every letter in a cell of one even size: letters are shown pixel for pixel, and one
    pixel of the DS is 2.5 of the original's coordinates."""
    all_ = letters(path)
    h = all_[0].shape[0]
    tw, th = (max(c.shape[1] for c in all_) + 1) & ~1, (h + 1) & ~1
    cells = []
    for c in all_:
        cell = np.zeros((th, tw, 4), np.uint8)
        cell[:h, :c.shape[1]] = c
        cells.append(cell)
    return cells, tw, th


FONT_COLUMNS = 96


def convert_font(ident, path):
    cells, tw, th = letter_cells(path)
    s, t, per, rows = layout(len(cells), tw, th)
    colours, idx, _ = indexed(cells, 15)               # one palette: a line of text is one texture setting
    fmt, pal, tex = 3, palette_bytes(colours, 16), texture(idx, 3, s, per, rows)
    cw, ch = tw * 5 // 2, th * 5 // 2
    return descriptor(ident, FONT_COLUMNS * cw, ch, cw, ch, tw, th, per, FONT_COLUMNS, s, t, fmt, 4, 1, rows) + pal + tex


def font_glyphs(path):
    """Place and width of each letter; the width in DS pixels, its outline shared with the next."""
    _, tw, _ = letter_cells(path)
    return b"".join(struct.pack("<HBB", i * tw * 5 // 2, c.shape[1], 0) for i, c in enumerate(letters(path)))


# --- The lower screen (src/ds/Lower.cpp) ---

UI_COLOURS = [(0, 0, 0), (255, 255, 255), (176, 184, 200), (24, 32, 88), (72, 144, 240), (255, 240, 96), (232, 152, 32),
              (120, 16, 16), (16, 88, 24), (128, 88, 8), (16, 40, 128), (240, 64, 56), (72, 200, 72), (248, 208, 40), (64, 128, 248), (40, 40, 48)]


# 16 x 16 pictures of the lower screen, in this order (Lower.cpp, Icon)
ICONS = [("powerups/small", 16, 16), ("menu/menu_mode_small", 16, 16), ("world/world_powerupssmall", 16, 16), ("FILTERS", 16, 16),
         ("menu/menu_player_select", 34, 32), ("menu/menu_boxed_numbers", 16, 16), ("menu/score_cards", 16, 16), ("menu/score_coins", 16, 16)]


def convert_ui(paths):
    """A dark copy of the menu background with 127 colours, small pictures with 64, the colours of
    the panels, and the original's fonts: letters in up to 5 shades, 1 the outline."""
    im = Image.open(paths["gfx/packs/Classic/menu/menu_background.png"]).convert("RGB").resize((256, 192), Image.LANCZOS)
    px = (np.array(im) * 0.45).astype(np.uint8)
    pal, idx = quantise(px.reshape(-1, 3), 127)
    icons, starts = [], []
    for name, w, h in ICONS:
        starts.append(len(icons))
        rel = f"gfx/packs/Classic/{name}.png" if name != "FILTERS" else "gfx/packs/Classic/menu/menu_map_flags.png"
        a = rgba(paths[rel])
        if name == "menu/menu_player_select":          # nobody, player, computer
            a = a[206:238, 32:32 + 3 * 34]
        if name == "menu/menu_boxed_numbers":          # of the four players, in the four colours
            a = a[:, :64]
        for y in range(0, a.shape[0] - h + 1, h):
            for x in range(0, a.shape[1] - w + 1, w):
                icons.append(scale(a[y:y + h, x:x + w], 16, 16))
    small, cells, _ = indexed(icons, 64)
    v = np.zeros(256, np.uint16)
    v[1:1 + len(pal)] = c15(pal)
    v[128:128 + len(small)] = c15(small)
    v[192:192 + len(UI_COLOURS)] = c15(np.array(UI_COLOURS))
    out = {"ui/lower.bin": v.tobytes() + (idx + 1).astype(np.uint8).tobytes(),
           "ui/icons.bin": struct.pack(f"<{len(starts)}H", *starts) + b"".join(np.where(c > 0, c.astype(int) + 127, 0).astype(np.uint8).tobytes() for c in cells)}
    for name in ("small", "large"):
        shapes = letters(paths[f"gfx/packs/Classic/menu/menu_font_{name}.png"])
        flat = np.concatenate([c.reshape(-1, 4) for c in shapes])
        colours = [tuple(int(k) for k in c) for c in np.unique(flat[flat[:, 3] > 0][:, :3], axis=0)]
        colours.sort(key=sum)
        shade = {c: 1 if i == 0 else max(2, 5 - (i - 1)) for i, c in enumerate(colours)}
        head, body = b"", b""
        for c in shapes:
            head += struct.pack("<HBB", len(body), c.shape[1], 0)
            body += bytes(shade[tuple(int(k) for k in p[:3])] if p[3] else 0 for p in c.reshape(-1, 4))
        out[f"ui/{name}.fnt"] = struct.pack("<BBBB", shapes[0].shape[0], len(shapes), 0, 0) + head + body
    return out


# --- Characters -------------------------------------------------------------------

def convert_skin(job):
    """6 pictures, the first two again at their full size, all at half size, and 36 palettes: 4 team colours in 9 states (normal, invincible x 3, ...).

    The original replaces single colours. A scaled pixel mixes several, so every pixel is
    a point of 36 colours, and pixels with similar points share a palette entry."""
    path, table = job
    a = rgba(path)
    keys = {tuple(int(v) for v in table[0, x]): x for x in range(table.shape[1])}
    looks = np.repeat(a[None, :32, :192], 36, 0)
    for y in range(32):
        for x in range(192):
            k = keys.get(tuple(int(v) for v in a[y, x, :3])) if a[y, x, 3] else None
            if k is not None:
                looks[:, y, x, :3] = table[1:37, k]
    small = np.stack([np.stack([scale(looks[p, :, f * 32:f * 32 + 32], 13, 13) for f in range(6)]) for p in range(36)])
    solid = small[0, ..., 3] > 0
    points = small[..., :3][:, solid].transpose(1, 0, 2).reshape(int(solid.sum()), -1).astype(np.float32)
    # k-means from the most different points
    centres = [points[0]]
    d = ((points - centres[0]) ** 2).sum(1)
    while len(centres) < 15 and d.max() > 0:
        centres.append(points[int(d.argmax())])
        d = np.minimum(d, ((points - centres[-1]) ** 2).sum(1))
    centres = np.array(centres)
    for _ in range(12):
        near = ((points[:, None] - centres[None]) ** 2).sum(2).argmin(1)
        for k in range(len(centres)):
            if (near == k).any():
                centres[k] = points[near == k].mean(0)
    near = ((points[:, None] - centres[None]) ** 2).sum(2).argmin(1)
    idx = np.zeros(solid.shape, np.uint8)
    idx[solid] = near + 1
    pals = b"".join(palette_bytes(centres.reshape(len(centres), 36, 3)[:, p].clip(0, 255).round().astype(np.uint8), 16) for p in range(36))
    # At full size: 32 x 32, the same palettes
    full = looks[:, :, :64]
    seen = full[0, ..., 3] > 0
    points = full[..., :3][:, seen].transpose(1, 0, 2).reshape(int(seen.sum()), -1).astype(np.float32)
    big = np.zeros(seen.shape, np.uint8)
    big[seen] = ((points[:, None] - centres[None]) ** 2).sum(2).argmin(1) + 1
    # And at half size, for the closer view of a match
    near = np.stack([np.stack([scale(looks[p, :, f * 32:f * 32 + 32], 16, 16) for f in range(6)]) for p in range(36)])
    seen = near[0, ..., 3] > 0
    points = near[..., :3][:, seen].transpose(1, 0, 2).reshape(int(seen.sum()), -1).astype(np.float32)
    half = np.zeros(seen.shape, np.uint8)
    half[seen] = ((points[:, None] - centres[None]) ** 2).sum(2).argmin(1) + 1
    # each 64 texels wide, 4 small cells in a row
    return pals + texture(list(idx), 3, 3, 4, 26) + texture([big], 3, 3, 1, 32) + texture(list(half), 3, 3, 4, 32)


# --- Maps ---------------------------------------------------------------------------

class Reader:
    def __init__(self, f): self.f = f
    def raw(self, n):
        b = self.f.read(n)
        if len(b) != n: raise EOFError
        return b
    def u32(self): return struct.unpack("<I", self.raw(4))[0]
    def picture(self, w, h): return np.frombuffer(self.raw(w * h * 4), np.uint8).reshape(h, w, 4)


def animation(frames):
    """8 x 8 blocks that change: (blocks, tiles). A block names its tile in each of 4 frames."""
    if len(frames) < 4:
        return struct.pack("<HH", 0, 0)
    tiles, blocks = {}, b""
    n = 0
    for y in range(0, frames[0].shape[0], 8):
        for x in range(0, frames[0].shape[1], 8):
            b = [f[y:y + 8, x:x + 8].tobytes() for f in frames]
            if b[0] == b[1] == b[2] == b[3]:
                continue
            blocks += struct.pack("<BB4H", x // 8, y // 8, *(tiles.setdefault(k, len(tiles)) for k in b))
            n += 1
    blocks += b"\0" * (-len(blocks) % 4)               # the ARM9 reads the tiles in words
    return struct.pack("<HH", n, len(tiles)) + blocks + b"".join(tiles)


def big_platform(frames, w, h, size):
    """A platform like a whole airship: blocks of 80 x 80, `size` texels each. Every different block is
    there once, and a table (frames x lines x columns) says which one is where; 65535: nothing."""
    cols, lines = -(-w // 80), -(-h // 80)
    known, cells, table = {}, [], []
    for f in frames:
        whole = np.zeros((lines * 80, cols * 80, 4), np.uint8)
        whole[:h, :w] = f
        small = scale(whole, cols * size, lines * size)
        for y in range(lines):
            for x in range(cols):
                c = small[y * size:(y + 1) * size, x * size:(x + 1) * size]
                if not c[..., 3].any():
                    table.append(65535)
                    continue
                key = c.tobytes()
                if key not in known:
                    known[key] = len(cells)
                    cells.append(c)
                table.append(known[key])
    pal, idx, _ = indexed(cells, 255)
    s, t, per, rows = layout(len(cells), size, size)
    entry = descriptor(0, w, h, 80, 80, size, size, per, len(frames), s, t, 4, 16, 1, rows) + palette_bytes(pal, 256) + texture(idx, 4, s, per, rows)
    return entry + b"\0" * (-len(entry) % 4) + struct.pack(f"<{len(table)}H", *table)


def layer(frames, w, h, opaque):
    """RGBA frames of one layer -> palette and index pictures."""
    small = [scale(f, w, h) for f in frames]
    if opaque:
        for s in small: s[..., 3] = 255
    pal, idx, _ = indexed(small, 255)
    return palette_bytes(pal, 256), idx


MINIMAP_W, MINIMAP_H = 144, 108                        # on the lower screen: src/ds/Lower.cpp


def bake(job):
    """The maps of one exporter process -> {map file: entry}."""
    first, step = job
    p = subprocess.Popen([str(EXE), str(OUT), "bake", str(first), str(step)], stdout=subprocess.PIPE, bufsize=1 << 20)
    r, out = Reader(p.stdout), {}
    while True:
        head = p.stdout.read(4)
        if len(head) < 4:
            break
        assert head == b"PBAK", head
        name = r.raw(r.u32()).decode()
        back = [r.picture(640, 480) for _ in range(r.u32())]
        front = [r.picture(640, 480) for _ in range(r.u32())]
        areas = [struct.unpack("<4i", r.raw(16)) for _ in range(r.u32())]
        platforms = []
        for _ in range(r.u32()):
            w, h = r.u32(), r.u32()
            platforms.append((w * 32, h * 32, [r.picture(w * 32, h * 32) for _ in range(r.u32())]))
        # The menus show the arena itself; its preview, with blocks and items, is the small map of a match
        small = Image.fromarray(r.picture(320, 240), "RGBA")
        small.alpha_composite(Image.fromarray(r.picture(320, 240), "RGBA"))
        thumb = r.picture(160, 120)

        parts = []                                     # each: LZ4 block, or empty
        def part(data):
            parts.append((len(data), lz4.block.compress(data, mode="high_compression", compression=12, store_size=False) if data else b""))
        def arena(w, h):                               # five parts: see Part in src/ds/Video.cpp
            pal, idx = layer(back, w, h, True)
            part(pal + idx[0].tobytes())
            part(animation(idx))
            # The front layer, only the lines that have something
            pal, idx = layer(front, w, h, False)
            used = np.nonzero(np.any(np.stack(idx), axis=(0, 2)))[0]
            if len(used):
                top, bottom = int(used[0]) & ~7, (int(used[-1]) | 7) + 1
                px = idx[0][top:bottom]                # textures are 256 wide: what is right of that goes into another
                part(struct.pack("<HH", top, bottom - top) + pal + px[:, :256].tobytes() + px[:, 256:].tobytes())
            else:
                part(b"")
            part(animation(idx))
            # Moving platforms, as pictures with one cell a frame
            blob = struct.pack("<I", len(platforms))
            for pw, ph, frames in platforms:
                tw, th = math.ceil(pw * w / 640 - 1e-9), math.ceil(ph * w / 640 - 1e-9)
                if tw * th * len(frames) > 12000:
                    entry = big_platform(frames, pw, ph, w // 8)
                else:
                    cells = [scale(f, tw, th) for f in frames]
                    fmt, pals, pb, tex, s, t, per, rows = pack_cells(cells)
                    entry = descriptor(0, pw, ph, pw, ph, tw, th, per, len(frames), s, t, fmt, 0, pals, rows) + pb + tex
                blob += entry + b"\0" * (-len(entry) % 4)
            part(blob)
        arena(256, 192)
        pal, idx = layer([thumb], 64, 48, True)
        part(pal + idx[0].tobytes())
        arena(320, 240)
        px = np.array(small.convert("RGB").resize((MINIMAP_W, MINIMAP_H), Image.LANCZOS))
        pal, idx = quantise(px.reshape(-1, 3), 127)
        part(palette_bytes(pal, 128) + (idx + 1).astype(np.uint8).tobytes())
        at, table, body = 8 * len(parts), b"", b""
        for size, data in parts:                       # {offset, unpacked size}
            table += struct.pack("<II", at + len(body), size)
            body += data + b"\0" * (-len(data) % 4)
        out[name] = table + body
    if p.wait():
        raise SystemExit(f"map export {first} failed")
    return out


# --- Sound -------------------------------------------------------------------------

STEPS = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143,
         157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552,
         1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487,
         12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767]
MOVES = [-1, -1, -1, -1, 2, 4, 6, 8]


def adpcm(pcm):
    """DS IMA ADPCM: a header with the start state, then 4 bits a sample."""
    pred, index = int(pcm[0]), 0
    out = bytearray(struct.pack("<hH", pred, 0))
    low = None
    for s in pcm.tolist():
        step = STEPS[index]
        d = s - pred
        n = 8 if d < 0 else 0
        d = abs(d)
        diff = step >> 3
        if d >= step: n |= 4; d -= step; diff += step
        if d >= step >> 1: n |= 2; d -= step >> 1; diff += step >> 1
        if d >= step >> 2: n |= 1; diff += step >> 2
        pred = max(-32767, pred - diff) if n & 8 else min(32767, pred + diff)
        index = min(88, max(0, index + MOVES[n & 7]))
        if low is None: low = n
        else: out.append(low | n << 4); low = None
    return bytes(out)


def convert_sound(job):
    """Any sound file -> rate, number of samples, ADPCM."""
    path, rate = job
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", str(path), "-ac", "1", "-ar", str(rate), "-f", "s16le", "-"],
                         capture_output=True, check=True).stdout
    pcm = np.frombuffer(raw, "<i2")
    pcm = np.concatenate([pcm, np.zeros(-len(pcm) % 8, "<i2")])
    return struct.pack("<II", rate, len(pcm)) + adpcm(pcm)


# --- Android -------------------------------------------------------------------------
# The phone draws the original's pictures at their full size (src/android/Screen.cpp). An entry is
# plat::Image, colours (0: 4 bytes a pixel), packed size, then deflated: colours, pixels.

LETTER_SIZE = 2                                        # a pixel of a letter is 2 x 2 of the game's (gfxFont.cpp)


def packed_picture(ident, a):
    h, w = a.shape[:2]
    a = a.copy()
    a[a[..., 3] == 0] = 0
    colours, idx = np.unique(a.reshape(-1, 4).copy().view(np.uint32).reshape(-1), return_inverse=True)
    n = len(colours) if len(colours) <= 256 else 0
    data = colours.astype("<u4").tobytes() + idx.astype(np.uint8).tobytes() if n else a.tobytes()
    data = zlib.compress(data, 9)
    return descriptor(ident, w, h, w, h, w, h, 1, 1, 0, 0, 0, 0, 0, 0) + struct.pack("<II", n, len(data)) + data


def phone_picture(job):
    ident, rel, path = job
    if "#" in rel:
        return packed_picture(ident, np.array(match_picture(path, int(rel[-5])).convert("RGBA")))
    if "font" in Path(path).name:
        cells, tw, th = letter_cells(path)
        a = np.concatenate(cells, 1)
        return packed_picture(ident, a.repeat(LETTER_SIZE, 0).repeat(LETTER_SIZE, 1))
    return packed_picture(ident, rgba(path))


def phone_glyphs(path):
    _, tw, _ = letter_cells(path)
    return b"".join(struct.pack("<HBB", i * tw * LETTER_SIZE, c.shape[1], 0) for i, c in enumerate(letters(path)))


def phone_icons(paths):
    """The icons of the menus at the original's size, 32 x 32, in the order of ICONS: groups, then a strip."""
    icons, starts = [], []
    for name, w, h in ICONS:
        starts.append(len(icons))
        a = rgba(paths[f"gfx/packs/Classic/{name}.png" if name != "FILTERS" else "gfx/packs/Classic/menu/menu_map_flags.png"])
        if name == "menu/menu_player_select":
            a = a[206:238, 32:32 + 3 * 34]
        if name == "menu/menu_boxed_numbers":
            a = a[:, :64]
        for y in range(0, a.shape[0] - h + 1, h):
            for x in range(0, a.shape[1] - w + 1, w):
                c = a[y:y + h, x:x + w]
                icons.append(c.repeat(2, 0).repeat(2, 1) if w == 16 else c[:, 1:33])
    strip = np.concatenate([np.concatenate(icons[i:i + 32] + [np.zeros((32, 32, 4), np.uint8)] * (32 - len(icons[i:i + 32])), 1) for i in range(0, len(icons), 32)])
    return struct.pack(f"<{len(starts)}H", *starts), strip


def phone_sound(path):
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", str(path), "-ac", "1", "-ar", "44100", "-f", "s16le", "-"], capture_output=True, check=True).stdout
    return struct.pack("<I", len(raw)) + zlib.compress(raw, 9)


def phone_pack(files, paths, pictures, skins, table, ex):
    pictures = pictures + ["ui/icons.png"]
    files["ui/icons.starts"], strip = phone_icons(paths)
    files.update(zip(pictures, ex.map(phone_picture, [(i, r, paths[r]) for i, r in enumerate(pictures[:-1])], chunksize=8)))
    files["ui/icons.png"] = packed_picture(len(pictures) - 1, strip)
    for r in pictures:
        if "font" in Path(r).name:
            files[r + ".glyphs"] = phone_glyphs(paths[r])
    for i, r in enumerate(skins):
        files[r] = struct.pack("<H", i) + b"\0\0" + packed_picture(i, rgba(paths[r]))
    files["ui/skins.pal"] = struct.pack("<I", table.shape[1]) + table[:37].tobytes()
    with ThreadPoolExecutor(12) as th:
        effects = [r for r in paths if r.startswith("sfx/") and r.endswith((".wav", ".ogg"))]
        files.update(zip(effects, th.map(lambda r: phone_sound(paths[r]), effects)))
    for r in paths:
        if r.startswith("music/") and r.endswith((".ogg", ".wav")):
            files[r] = paths[r].read_bytes()           # Android plays it itself
    files["maps/cache/mapsummary.txt"] = subprocess.run([str(EXE), str(OUT), "summary"], capture_output=True, check=True).stdout.replace(b"\r", b"")
    write_pack(ROOT / "builds" / "android" / "smw.pak", files)
    print(f"{len(files)} files, {(ROOT / 'builds' / 'android' / 'smw.pak').stat().st_size / 1e6:.1f} MB")


# --- The pack ------------------------------------------------------------------------

def write_pack(path, files):
    """files: {name: bytes}. Directories get entries of their own; equal files share their bytes."""
    dirs = set()
    for n in files:
        while "/" in n:
            n = n.rsplit("/", 1)[0]
            dirs.add(n)
    names = sorted([n.encode() for n in files] + [d.encode() for d in dirs])
    blob = b"".join(n + b"\0" for n in names)
    at = 16 + 12 * len(names) + len(blob)
    table, body, nameat, seen = b"", [], 0, {}
    for n in names:
        data = files.get(n.decode())
        if data is None:
            table += struct.pack("<III", nameat, 0, 0xFFFFFFFF)
        else:
            if data not in seen:
                pad = -at % 4
                body.append(b"\0" * pad + data)
                seen[data] = at + pad
                at += pad + len(data)
            table += struct.pack("<III", nameat, seen[data], len(data))
        nameat += len(n) + 1
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(struct.pack("<4sIII", b"SMWP", len(names), len(blob), 0) + table + blob + b"".join(body))


def main():
    raw_only = "--raw" in sys.argv
    files = {}
    everything = sorted(p for p in DATA.rglob("*") if p.is_file())
    paths = {p.relative_to(DATA).as_posix(): p for p in everything}
    paths = {r: p for r, p in paths.items() if wanted(r)}
    skins = [r for r in paths if r.startswith("gfx/skins/") or "/modeskins/" in r]
    pictures = [r for r in paths if r.endswith(".png") and r not in skins and not r.endswith("/palette.png")]
    for r in [r for r in pictures if r.endswith("menu/menu_match_select.png")]:
        for n in range(4):                             # single game, tournament, tour, minigame
            paths[f"{r}#{n}.png"] = paths[r]
            pictures.append(f"{r}#{n}.png")
        pictures.remove(r)
    for r, p in paths.items():
        if r.endswith((".map", ".txt", ".tls")):
            files[r] = p.read_bytes()
    table = np.array(Image.open(paths["gfx/packs/Classic/palette.png"]).convert("RGB"))
    code = Path(__file__).read_bytes()
    sums = lambda rs: [hashlib.sha256(paths[r].read_bytes()).digest() for r in rs]

    with ProcessPoolExecutor(min(20, os.cpu_count() or 4)) as ex:
        if "--android" in sys.argv:
            return phone_pack(files, paths, pictures, skins, table, ex)
        jobs = [(i, r, paths[r]) for i, r in enumerate(pictures)]
        art = cached("pictures", [code.split(b"# --- The lower screen")[0]] + sums(pictures), lambda: list(ex.map(convert_picture, jobs, chunksize=8)))
        files.update(zip(pictures, art))
        for r in pictures:
            if "font" in Path(r).name:
                files[r + ".glyphs"] = font_glyphs(paths[r])
        files.update(convert_ui(paths))
        looks = cached("skins", [code.split(b"# --- Maps")[0]] + sums(skins), lambda: list(ex.map(convert_skin, [(paths[r], table) for r in skins], chunksize=2)))
        for i, r in enumerate(skins):
            files[r] = struct.pack("<H", i) + b"\0\0" + looks[i]

        audio = [r for r in paths if r.endswith((".wav", ".ogg"))]
        if raw_only:
            files.update((r, b"") for r in audio)
        else:
            jobs = [(paths[r], 32000 if r.startswith("music/") else 22050) for r in audio]
            done = cached("sound", [code.split(b"# --- Sound")[1].split(b"# --- The pack")[0]] + sums(audio), lambda: list(ex.map(convert_sound, jobs)))
            files.update(zip(audio, done))

            maps = sorted(r for r in paths if r.endswith(".map"))
            lanes = 20
            made = {}
            for part in cached("maps", [code.split(b"# --- Sound")[0]] + sums(maps) + sums(pictures) + [(ROOT / "src/host/Bake.cpp").read_bytes()],
                               lambda: list(ex.map(bake, [(i, lanes) for i in range(lanes)]))):
                made.update(part)
            assert set(made) == set(maps), (len(made), len(maps))
            for r, data in made.items():
                files[r + ".gfx"] = data
            files["maps/cache/mapsummary.txt"] = subprocess.run([str(EXE), str(OUT), "summary"], capture_output=True, check=True).stdout.replace(b"\r", b"")
    target = OUT / "data.pak" if raw_only else ROOT / "builds" / "nitro" / "data.pak"
    write_pack(target, files)
    if raw_only:
        with open(OUT / "raw.bin", "wb") as f:
            f.write(struct.pack("<III", len(pictures), len(skins), table.shape[1]) + table.tobytes())
            f.write(b"\0" * (-(12 + table.size) % 4))
            for r in pictures + skins:
                if "#" in r:
                    a = np.array(match_picture(paths[r], int(r[-5])).convert("RGBA"))
                elif "font" in Path(r).name:           # letters in cells as in convert_font
                    cells, tw, th = letter_cells(paths[r])
                    a = np.zeros((th * 5 // 2, FONT_COLUMNS * tw * 5 // 2, 4), np.uint8)
                    for i, c in enumerate(cells):
                        a[:, i * tw * 5 // 2:(i + 1) * tw * 5 // 2] = np.array(Image.fromarray(c, "RGBA").resize((tw * 5 // 2, th * 5 // 2), Image.NEAREST))
                else:
                    a = rgba(paths[r])
                f.write(struct.pack("<II", *a.shape[1::-1]) + a.tobytes())
    print(f"{len(files)} files, {target.stat().st_size / 1e6:.1f} MB")


if __name__ == "__main__":
    main()

"""Read an SMW v1.8.x .map file (upstream src/common/map/MapReader18xx.cpp)."""
import struct


class Map:
    W, H, LAYERS = 20, 15, 4

    def __init__(self, path):
        self.d = open(path, "rb").read()
        self.p = 0
        i32, f32, i8 = self.i32, self.f32, self.i8
        self.version = [i32() for _ in range(4)]
        assert self.version[:2] == [1, 8], self.version
        patch = self.version[2] * 10 + self.version[3]
        self.filters = [i32() for _ in range(13)]
        self.tilesets = [(i32(), self.text()) for _ in range(i32())]
        self.tiles, self.blocks = {}, {}
        for y in range(15):
            for x in range(20):
                for k in range(4):
                    self.tiles[x, y, k] = (i8(), i8(), i8())
                self.blocks[x, y] = (i8(), i8() != 0)
        self.background = self.text()
        self.switches = [i32() for _ in range(4)]
        self.platforms = []
        for _ in range(i32()):
            w, h = i32(), i32()
            # stored column by column
            tiles = [((i8(), i8(), i8()), i32()) for _ in range(w * h)]
            layer = i32() if self.version[2] or self.version[3] else 2
            kind = i32()
            path = [f32() for _ in range({0: 5, 1: 4, 2: 6}[kind])]
            self.platforms.append(dict(w=w, h=h, tiles=tiles, layer=layer, kind=kind, path=path))
        self.items = [(i32(), i32(), i32()) for _ in range(i32())]
        self.hazards = [dict(type=i32(), ix=i32(), iy=i32(), i=[i32() for _ in range(5)], f=[f32() for _ in range(5)])
                        for _ in range(i32())]
        self.eyecandy = [i32() for _ in range(3 if patch >= 2 else 1)]
        self.music = i32()
        self.types, self.warps, self.nospawn = {}, {}, {}
        for y in range(15):
            for x in range(20):
                self.types[x, y] = i32()
                self.warps[x, y] = (i32(), i32(), i32())           # direction, connection, id
                self.nospawn[x, y] = [i8() != 0 for _ in range(6)]
        self.switchblocks = [(i8(), i8(), i8()) for _ in range(i32())]
        self.exits = [[i32() for _ in range(10)] for _ in range(i32())]
        self.spawns = [[[i32() for _ in range(5)] for _ in range(i32())] for _ in range(6)]
        self.draws = [[i32() for _ in range(4)] for _ in range(i32())]

    def _u(self, f, n):
        v = struct.unpack_from(f, self.d, self.p)[0]
        self.p += n
        return v

    def i32(self): return self._u("<i", 4)
    def f32(self): return self._u("<f", 4)
    def i8(self): return self._u("b", 1)

    def text(self):
        n = self.i32()
        s = self.d[self.p:self.p + n]
        self.p += n
        return s.split(b"\0")[0].decode("latin1")

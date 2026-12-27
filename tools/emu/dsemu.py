"""Drive the Smash64DS accurate melonDS build off screen, muted and without focus.

Library and CLI. One console uses emulators/melonds/melonDS.exe (byte-identical
to Smash64DS_Port/emulators/melonds), two linked consoles use emulators/melonds-mp
(the same project's build with MELONDS_MP_INSTANCES). Both run the interpreter
(JIT off), DS mode, software renderer. The binaries are copied from the
Smash64DS checkout on first use and are git-ignored.

Every key press goes through the emulator's own keyboard mapping (WM_KEYDOWN to
its window), so runs test the real input path. Screens are captured with
PrintWindow, so nothing needs to be visible or in front.

  python tools/emu/dsemu.py shot out.png --wait 3 --keys "A,wait:1,RIGHT:0.5"
"""
import argparse, ctypes as C, ctypes.wintypes as W, hashlib, os, shutil, socket
import struct, subprocess, sys, time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SMASH = ROOT.parent / "Smash64DS_Port" / "emulators"
SINGLE_SHA = "de80e46bdcf1fd986162de6affd9ee1148f8c40565dbaf667b9c2b3ef5475715"
NM = r"C:\devkitPro\devkitARM\bin\arm-none-eabi-nm.exe"

# DS button -> (Windows virtual key, Qt key code written to melonDS.toml)
KEYS = {
    "A": (0x58, 0x58), "B": (0x5A, 0x5A), "X": (0x53, 0x53), "Y": (0x41, 0x41),
    "L": (0x51, 0x51), "R": (0x57, 0x57), "START": (0x4E, 0x4E), "SELECT": (0x4D, 0x4D),
    "UP": (0x49, 0x49), "DOWN": (0x4B, 0x4B), "LEFT": (0x4A, 0x4A), "RIGHT": (0x4C, 0x4C),
}
# Consoles of one process need keys of their own: Qt tracks a key once per
# process, so the same key in two windows loses a press or a release.
KEYS2 = {n: (ord(k), ord(k)) for n, k in zip(KEYS, "ERTYUOPDFGHC")}
KEYSETS = [KEYS, KEYS2]
QT_NAMES = {"UP": "Up", "DOWN": "Down", "LEFT": "Left", "RIGHT": "Right",
            "START": "Start", "SELECT": "Select"}

u32, g32, k32 = C.windll.user32, C.windll.gdi32, C.windll.kernel32
u32.SetProcessDPIAware()
WNDENUM = C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
for f, res, args in (
    (u32.GetDC, W.HDC, [W.HWND]), (u32.ReleaseDC, C.c_int, [W.HWND, W.HDC]),
    (u32.PrintWindow, W.BOOL, [W.HWND, W.HDC, W.UINT]),
    (u32.PostMessageW, W.BOOL, [W.HWND, W.UINT, W.WPARAM, W.LPARAM]),
    (u32.SetWindowPos, W.BOOL, [W.HWND, W.HWND] + [C.c_int] * 4 + [W.UINT]),
    (g32.CreateCompatibleDC, W.HDC, [W.HDC]),
    (g32.CreateCompatibleBitmap, W.HBITMAP, [W.HDC, C.c_int, C.c_int]),
    (g32.SelectObject, W.HGDIOBJ, [W.HDC, W.HGDIOBJ]), (g32.DeleteObject, W.BOOL, [W.HGDIOBJ]),
    (g32.DeleteDC, W.BOOL, [W.HDC]),
    (g32.GetDIBits, C.c_int, [W.HDC, W.HBITMAP, W.UINT, W.UINT, C.c_void_p, C.c_void_p, W.UINT]),
):
    f.restype, f.argtypes = res, args


def install(mp=False):
    """Copy the emulator from the Smash64DS checkout if it is not here yet."""
    name = "melonds-mp" if mp else "melonds"
    exe = ROOT / "emulators" / name / "melonDS.exe"
    if not exe.exists():
        if not (SMASH / name / "melonDS.exe").exists():
            raise SystemExit(f"Put the emulator at {exe}\n(see \"Tests\" in README.md)")
        exe.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(SMASH / name / "melonDS.exe", exe)
    if not mp:
        sha = hashlib.sha256(exe.read_bytes()).hexdigest()
        if sha != SINGLE_SHA:
            raise SystemExit(f"{exe} is not the Smash64DS melonDS build ({sha})")
    return exe


def config(instances, gdb_port, limit_fps, fps, volume=0):
    out = [f"""PauseLostFocus = false
AudioSync = false
LimitFPS = {str(limit_fps).lower()}
TargetFPS = {float(fps)}
[Emu]
ConsoleType = 0
DirectBoot = true
ExternalBIOSEnable = false
[JIT]
Enable = false
[3D]
Renderer = 0
[Screen]
UseGL = false
[DLDI]
Enable = false
[MP]
AudioMode = 1
RecvTimeout = 25
"""]
    for i in range(instances):
        n = f"Instance{i}"
        out.append(f"[{n}]\nSaveFilePath = \"\"\n[{n}.Audio]\nVolume = {volume}\n"
                   f"[{n}.Firmware]\nUsername = \"PLAYER{i + 1}\"\n"
                   f"[{n}.Gdb]\nEnabled = true\n"
                   f"[{n}.Gdb.ARM9]\nPort = {gdb_port + 10 * i}\nBreakOnStartup = false\n"
                   f"[{n}.Gdb.ARM7]\nPort = {gdb_port + 10 * i + 1}\nBreakOnStartup = false\n"
                   f"[{n}.Window0]\nEnabled = true\nShowOSD = false\nScreenLayout = 0\n"
                   f"ScreenGap = 0\nScreenSizing = 0\nScreenFilter = false\nIntegerScaling = false\n"
                   f"[{n}.Keyboard]\n")
        out += [f"{QT_NAMES.get(k, k)} = {v[1]}\n" for k, v in KEYSETS[i].items()]
    return "".join(out)


class Gdb:
    """Minimal remote-protocol client for the melonDS ARM9 stub."""
    def __init__(self, port):
        for left in range(20, -1, -1):           # the stub may open its port late
            try:
                self.s = socket.create_connection(("127.0.0.1", port), timeout=10)
                break
            except ConnectionRefusedError:
                if not left:
                    raise
                time.sleep(0.5)
        self.buf = b""
        self.s.sendall(b"+")    # the stub takes a new client's first byte as its hello
        self.running = True

    def _recv(self):
        while True:
            i = self.buf.find(b"$")
            j = self.buf.find(b"#", i + 1) if i >= 0 else -1
            if j >= 0 and len(self.buf) >= j + 3:
                pkt = self.buf[i + 1:j]
                self.buf = self.buf[j + 3:]
                self.s.sendall(b"+")
                return pkt.decode("latin1")
            d = self.s.recv(65536)
            if not d:
                raise ConnectionError("gdb stub closed")
            self.buf += d

    def _send(self, body):
        b = body.encode("latin1")
        self.s.sendall(b"$" + b + b"#%02x" % (sum(b) & 255))

    def cmd(self, body):
        self._send(body)
        r = self._recv()
        while r[:1] in "ST" and body != "?":     # late answer to an extra stop request
            r = self._recv()
        return r

    def halt(self):
        # The stub now and then misses a stop request: ask again.
        for _ in range(12):
            if not self.running:
                return
            self.s.sendall(b"\x03")
            self.s.settimeout(1)
            try:
                self._recv()
                self.running = False
            except TimeoutError:
                pass
            finally:
                self.s.settimeout(10)
        if self.running:
            raise TimeoutError("the gdb stub does not stop the console")

    def resume(self):
        if not self.running:
            self._send("c")
            self.running = True

    def read(self, addr, n):
        out = b""
        while len(out) < n:
            m = min(512, n - len(out))
            r = self.cmd(f"m{addr + len(out):x},{m:x}")
            if r.startswith("E") and len(r) == 3:
                raise IOError(f"read {addr:#x}: {r}")
            out += bytes.fromhex(r)
        return out

    def write(self, addr, data):
        for i in range(0, len(data), 256):             # the stub drops longer packets
            part = data[i:i + 256]
            r = self.cmd(f"M{addr + i:x},{len(part):x}:{part.hex()}")
            if r != "OK":
                raise IOError(f"write {addr + i:#x}: {r}")

    def regs(self):
        raw = bytes.fromhex(self.cmd("g")[:17 * 8])
        return struct.unpack("<%dI" % (len(raw) // 4), raw)


class Console:
    def __init__(self, emu, index, hwnd, port):
        self.emu, self.index, self.hwnd, self.port = emu, index, hwnd, port
        self._gdb = None

    # --- input ---
    def down(self, *names):
        for n in names:
            vk = KEYSETS[self.index][n][0]
            u32.PostMessageW(self.hwnd, 0x100, vk, 1 | (u32.MapVirtualKeyW(vk, 0) << 16))

    def up(self, *names):
        for n in names:
            vk = KEYSETS[self.index][n][0]
            u32.PostMessageW(self.hwnd, 0x101, vk, 0xC0000001 | (u32.MapVirtualKeyW(vk, 0) << 16))

    def tap(self, *names, hold=0.1, after=0.1):
        self.down(*names)
        time.sleep(hold)
        self.up(*names)
        time.sleep(after)

    def touch(self, x, y, hold=0.1, after=0.1):
        """Stylus on the lower screen, in its own pixels."""
        r = W.RECT()
        u32.GetClientRect(self.hwnd, C.byref(r))
        at = (r.bottom - 192 + y) << 16 | x
        u32.PostMessageW(self.hwnd, 0x200, 0, at)
        u32.PostMessageW(self.hwnd, 0x201, 1, at)
        time.sleep(hold)
        u32.PostMessageW(self.hwnd, 0x202, 0, at)
        time.sleep(after)

    # --- pictures ---
    def shot(self, path=None):
        """Both screens as a 256x384 PIL image (top screen first)."""
        from PIL import Image
        r = W.RECT()
        u32.GetClientRect(self.hwnd, C.byref(r))
        w, h = r.right, r.bottom
        dc = u32.GetDC(self.hwnd)
        mem, bmp = g32.CreateCompatibleDC(dc), g32.CreateCompatibleBitmap(dc, w, h)
        old = g32.SelectObject(mem, bmp)
        u32.PrintWindow(self.hwnd, mem, 3)       # the first call may bring an older picture
        time.sleep(0.1)
        u32.PrintWindow(self.hwnd, mem, 3)
        g32.SelectObject(mem, old)
        head = struct.pack("<IiiHHIIiiII", 40, w, -h, 1, 32, 0, 0, 0, 0, 0, 0)
        data = C.create_string_buffer(w * h * 4)
        g32.GetDIBits(mem, bmp, 0, h, data, C.create_string_buffer(head, 64), 0)
        g32.DeleteObject(bmp); g32.DeleteDC(mem); u32.ReleaseDC(self.hwnd, dc)
        img = Image.frombuffer("RGB", (w, h), data.raw, "raw", "BGRX", 0, 1)
        img = img.crop((0, h - 384, 256, h))
        if path:
            Path(path).parent.mkdir(parents=True, exist_ok=True)
            img.save(path)
        return img

    # --- memory (symbols come from the ELF next to the ROM) ---
    @property
    def gdb(self):
        if self._gdb is None:
            self._gdb = Gdb(self.port)
            self._gdb.running = True
        return self._gdb

    def peek(self, sym, n=4, off=0):
        g = self.gdb
        was = g.running
        g.halt()
        d = g.read(self.emu.sym(sym) + off, n)
        if was:
            g.resume()
        return d

    def peek32(self, sym, off=0):
        return struct.unpack("<I", self.peek(sym, 4, off))[0]

    def poke(self, sym, data, off=0):
        g = self.gdb
        was = g.running
        g.halt()
        g.write(self.emu.sym(sym) + off, data)
        if was:
            g.resume()


def free_ports(port, consoles):
    """`port` or the next hundred in which every console's two stubs can listen."""
    while True:
        try:
            for i in range(consoles):
                for p in (port + 10 * i, port + 10 * i + 1):
                    with socket.socket() as s:
                        s.bind(("0.0.0.0", p))
            return port
        except OSError:
            port += 100


def die_with_us(proc):
    """The emulator ends with this Python process, however that ends (a Windows job object)."""
    k32.CreateJobObjectW.restype = W.HANDLE
    job = k32.CreateJobObjectW(None, None)
    info = C.create_string_buffer(144)                 # JOBOBJECT_EXTENDED_LIMIT_INFORMATION, 64-bit
    struct.pack_into("<I", info, 16, 0x2000)           # LimitFlags: KILL_ON_JOB_CLOSE
    k32.SetInformationJobObject(W.HANDLE(job), 9, info, 144)
    k32.AssignProcessToJobObject(W.HANDLE(job), W.HANDLE(int(proc._handle)))
    return job


class Emu:
    """`with Emu(rom) as e: e[0].tap("A")` -- always stops the emulator it started."""
    def __init__(self, rom=None, consoles=1, gdb_port=4700, limit_fps=True, fps=60.0):
        self.rom = Path(rom or ROOT / "SuperMarioWar.nds").resolve()
        self.n, self.port, self.limit, self.fps = consoles, free_ports(gdb_port, consoles), limit_fps, fps
        self._syms = None
        self.consoles = []

    def sym(self, name):
        if self._syms is None:
            txt = subprocess.run([NM, str(self.rom.with_suffix(".elf"))], capture_output=True, text=True).stdout
            self._syms = {p[-1]: int(p[0], 16) for p in (l.split() for l in txt.splitlines()) if len(p) == 3}
        return self._syms[name]

    def __getitem__(self, i):
        return self.consoles[i]

    def __enter__(self):
        exe = install(self.n > 1)
        run = exe.parent / f"run-{self.port}"        # private config per port
        run.mkdir(exist_ok=True)
        local = run / "melonDS.exe"
        if not local.exists() or local.stat().st_size != exe.stat().st_size:
            shutil.copy2(exe, local)
        (run / "melonDS.toml").write_text(config(self.n, self.port, self.limit, self.fps))
        env = dict(os.environ, MELONDS_MP_INSTANCES=str(self.n), MELONDS_NO_ACTIVATE="1")
        si = subprocess.STARTUPINFO(dwFlags=subprocess.STARTF_USESHOWWINDOW, wShowWindow=7)
        self.proc = subprocess.Popen([str(local), str(self.rom)], cwd=run, env=env, startupinfo=si,
                                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.job = die_with_us(self.proc)
        try:
            wins = self._windows()
            for i, h in enumerate(wins):
                self.consoles.append(Console(self, i, h, self.port + 10 * i))
        except BaseException:
            self.__exit__()
            raise
        return self

    def _windows(self):
        end = time.time() + 30
        while time.time() < end:
            found = []

            def cb(h, _):
                pid = W.DWORD()
                u32.GetWindowThreadProcessId(h, C.byref(pid))
                if pid.value == self.proc.pid and u32.IsWindowVisible(h):
                    t = C.create_unicode_buffer(200)
                    u32.GetWindowTextW(h, t, 200)
                    if "melonDS" in t.value:
                        found.append((t.value, h))
                return True
            u32.EnumWindows(WNDENUM(cb), 0)
            if len({name for name, _ in found}) >= self.n:   # and each has its own title by now
                time.sleep(0.3)
                # Instance n's title ends in "(n)", the first one's does not; window
                # handles come in any order.
                hs = [h for _, h in sorted(found, key=lambda f: int(f[0][-2]) if f[0].endswith(")") else 1)]
                for i, h in enumerate(hs):
                    self._place(h, i)
                time.sleep(0.3)
                return hs
            if self.proc.poll() is not None:
                raise SystemExit("melonDS exited at start")
            time.sleep(0.1)
        raise SystemExit("melonDS window did not appear")

    def _place(self, h, i):
        """Show without activating, off screen, with a 256x384 picture area."""
        u32.ShowWindow(h, 4)
        u32.SetWindowPos(h, 1, -4000 + 400 * i, 0, 300, 480, 0x10)
        c, r = W.RECT(), W.RECT()
        u32.GetClientRect(h, C.byref(c)); u32.GetWindowRect(h, C.byref(r))
        fw, fh = (r.right - r.left) - c.right, (r.bottom - r.top) - c.bottom
        menu = u32.GetSystemMetrics(15) and 0
        for bar in (21, 22, 20, 23, 24, 25, 26, 27, 28, 30, 32):   # Qt menu bar height varies by DPI
            u32.SetWindowPos(h, 1, -4000 + 400 * i, 0, 256 + fw, 384 + bar + fh, 0x10)
            break

    def __exit__(self, *a):
        for c in self.consoles:
            if c._gdb:
                try:
                    c._gdb.resume(); c._gdb.s.close()
                except OSError:
                    pass
        if self.proc.poll() is None:
            self.proc.kill()
            self.proc.wait()


def play(con, script):
    """"A,wait:1,RIGHT:0.5,RIGHT+B:1" -- taps, waits and holds, in order."""
    for step in filter(None, script.split(",")):
        name, _, arg = step.partition(":")
        if name == "wait":
            time.sleep(float(arg))
        else:
            con.tap(*name.split("+"), hold=float(arg or 0.1))


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cmd", choices=["shot"])
    ap.add_argument("out")
    ap.add_argument("--rom")
    ap.add_argument("--wait", type=float, default=3)
    ap.add_argument("--keys", default="")
    a = ap.parse_args()
    with Emu(a.rom) as e:
        time.sleep(a.wait)
        play(e[0], a.keys)
        e[0].shot(a.out)
        print("saved", a.out)

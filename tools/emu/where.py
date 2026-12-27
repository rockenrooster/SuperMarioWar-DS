"""Where a stuck ROM is: where.py script  -> program counter, link register and likely return addresses"""
import struct, subprocess, sys, time
import dsemu, try_ as t
A2L = r"C:\devkitPro\devkitARM\bin\arm-none-eabi-addr2line.exe"
with dsemu.Emu(gdb_port=5250) as e:
    c = e[0]
    time.sleep(4)
    for step in filter(None, sys.argv[1].split(",")):
        if step.startswith("match:"):
            a = step.split(":"); t.match(c, int(a[1]), int(a[2]), a[3], int(a[4]) if len(a) > 4 else 1)
        else: dsemu.play(c, step)
    for _ in range(3):
        c.gdb.halt(); r = c.gdb.regs(); c.gdb.resume(); time.sleep(0.3)
        print("pc", hex(r[15]), "lr", hex(r[14]), "sp", hex(r[13]), "mode", hex(r[16]) if len(r) > 16 else "")
    c.gdb.halt()
    r = c.gdb.regs()
    if r[13] == 0:                                     # the idle thread runs: look at the one that waits
        r = struct.unpack("<17I", c.peek("s_mainThread", 68))
        print("the main thread waits; blanks", c.peek32("_ZN2ds6blanksE"))
    stack = struct.unpack("<200I", c.gdb.read(r[13], 800))
    code = [r[15], r[14]] + [v for v in stack if 0x02000000 <= v < 0x020C0000 or 0x01FF8000 <= v < 0x02000000]
    print("regs", " ".join(f"{v:08x}" for v in r))
    print(subprocess.run([A2L, "-Cfpe", str(e.rom.with_suffix(".elf"))] + [hex(v & ~1) for v in code[:60]], capture_output=True, text=True).stdout)

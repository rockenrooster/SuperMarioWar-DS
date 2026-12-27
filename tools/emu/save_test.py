"""Settings survive switching off: changes one, plays, starts again with the same emulated
memory card and looks at the option.   python tools/emu/save_test.py"""
import sys
from PIL import ImageChops
import dsemu, script

plain = dsemu.config
dsemu.config = lambda *a, **k: plain(*a, **k).replace("[DLDI]\nEnable = false",
    '[DLDI]\nEnable = true\nImagePath = "card.bin"\nImageSize = 1\nReadOnly = false\nFolderSync = false\nFolderPath = ""')
PORT = 7100
card = dsemu.ROOT / f"emulators/melonds/run-{PORT}/card.bin"
OPTION = "press A run 30 press d press d press d press A run 5 press A run 5 "
CHANGE = "press A press r press r press A run 3 shot press B run 5 press B run 5 press u press u press u press r press A run 5 press L press R press L run 60"
shots = []
card.unlink(missing_ok=True)
for words in (OPTION + "shot " + CHANGE, OPTION + "shot"):
    with dsemu.Emu(gdb_port=PORT) as e:
        script.start(e[0])
        script.ds_run(e[0], script.parse(words.split()), shots)
card.unlink(missing_ok=True)
before, changed, again = (s.crop((100, 10, 230, 30)) for s in shots)   # the first option's value
ok = ImageChops.difference(before, changed).getbbox() and not ImageChops.difference(changed.crop((0, 6, 130, 20)), again.crop((0, 6, 130, 20))).getbbox()
print("ok    the changed option is still there" if ok else "FAIL  the option was not kept")
sys.exit(not ok)

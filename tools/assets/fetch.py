"""Gets the original game (code for reference, data for the ROM) into smw-upstream/, at the
versions this port was made from. Does nothing if it is there already."""
import subprocess, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WANT = [("smw-upstream", "https://github.com/mmatyas/supermariowar", "051723d0ecfe0e6b66ff7e57a1f66b74a0e41715"),
        ("smw-upstream/data", "https://github.com/mmatyas/supermariowar-data", "1139d89ef7e38368536317afd7db54cea2488d5b")]


def git(*a, cwd=ROOT): subprocess.run(["git", *a], cwd=cwd, check=True)


for folder, url, commit in WANT:
    at = ROOT / folder
    if at.exists() and any(at.iterdir()):
        print(folder, "is there")
        continue
    git("clone", "--no-checkout", "--filter=blob:none", url, str(at))
    git("-c", "core.autocrlf=false", "checkout", "-q", commit, cwd=at)

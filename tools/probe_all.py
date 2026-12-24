"""Runs the probe's independent parts side by side, then the speed test alone. python tools/probe_all.py"""
import os, subprocess, sys
from pathlib import Path
root = Path(__file__).resolve().parents[1]
exe = str(root / "build" / ("probe.exe" if os.name == "nt" else "probe"))
jobs = [(n, subprocess.Popen([exe, n], cwd=root, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True))
        for n in ("tones", "sweep", "fx", "cards", "keys", "bank0", "bank1", "bank2", "bank3", "stress")]
bad = 0
for n, j in jobs:
    print(j.communicate()[0], end=""); bad += j.returncode != 0
    if j.returncode: print("*** %s failed (%d)" % (n, j.returncode))
r = subprocess.run([exe, "speed"], cwd=root)
sys.exit(1 if bad or r.returncode else 0)

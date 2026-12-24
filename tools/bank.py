"""Sirenz factory programs: the source of truth. Writes src/sz_bank.h.

    python tools/bank.py            write the header (uses tools/bank_levels.json when it is there)
    python tools/bank.py --level    read build/levels0..3.txt (written by the probe) and store a Volume for every program
                                    so they all play at about the same loudness, then write the header

A program is a name plus the parameters that differ from the defaults (ids from tools/panel.py; a choice may be given
by its name). Names are moods and places, never brands or artists.
"""
import json, sys, pathlib
import panel

root = pathlib.Path(__file__).resolve().parents[1]
TARGET_DB = -17.0       # RMS of the probe's held key over three seconds
PEAK_MAX = 0.85
FLOOR_PEAK_DB = -15.5   # short sounds (zaps, beeps): their loudest fifth of a second reaches this at most


def prog(name, card, **kw):
    v = {"card": panel.CARDS.index(card)}
    for k, x in kw.items():
        assert k in panel.ID, (name, k)
        p = panel.params[panel.ID[k]]
        if isinstance(x, str):
            assert p[6] == "choice" and x in p[7], (name, k, x)
            x = p[7].index(x)
        v[k] = x
    return name, v


# etime with Time Mode Synced: 1/16=0, 1/8T=12.5, 1/16D=25, 1/8=37.5, 1/4T=50, 1/8D=62.5, 1/4=75, 1/4D=87.5, 1/2=100
D8, D8D, D4, D16D, T4, T8, D16 = 37.5, 62.5, 75, 25, 50, 12.5, 0

PROGRAMS = [
    # ---- the yard: classic wails ----
    prog("Call The Yard", "Classic Wail", esend=45, efb=58, spring=22),
    prog("Late Night Wail", "Classic Wail", rate=-18, esend=55, etime=D4, efb=68, ehigh=2400, spring=35, sdecay=2.8),
    prog("Morning Whoop", "Fast Whoop", esend=40, efb=50),
    prog("Whoop Chase", "Double Whoop", esend=48, etime=D8D, efb=62, ping=85, spring=18),
    prog("Falling Stars", "Fall Chirp", esend=55, etime=D8, efb=65, ping=80, head2=40),
    prog("Two Notes Calling", "Hi-Lo", speaker="Horn", esend=28, etime=D8, efb=40),
    prog("Patrol At Dusk", "Patrol Wail", speaker="Horn", esend=30, efb=35, spring=28),
    prog("Alley Yelp", "Patrol Yelp", speaker="Transistor", esend=35, etime=D16D, efb=45, drive=35),
    prog("Far Off Two Tone", "Two Tone", speaker="Horn", cutoff=62, spring=55, sdecay=3.0, esend=25, efb=30, width=130),
    prog("Station Bells", "Engine Bell", esend=30, etime=D4, efb=30, spring=30),
    prog("Storm Warning", "Air Raid", spring=45, sdecay=3.2, esend=30, etime=D4, efb=40, speaker="Horn", decay=10),
    prog("Wobble Meditation", "Sine Wobble", esend=50, efb=65, ehigh=2600, ping=70),
    prog("Deep Water Dive", "Deep Dive", esend=55, etime=D4, efb=70, ehigh=1800, elow=90, speaker="Scoop Bin", spring=30),
    prog("One Long Note", "Test Beeps", esend=50, etime=D8D, efb=60),
    prog("Secret Message", "Morse Tap", esend=60, etime=D8D, efb=75, ping=100, elow=400),
    prog("Fish Tank", "Bubble", esend=55, etime=D16D, efb=55, ping=100, spring=20),
    # ---- space and toys ----
    prog("Star Cannon", "Laser", esend=45, etime=D8, efb=55, ping=60),
    prog("Ray Gun Party", "Ray Zap", repeat=60, esend=48, etime=D8D, efb=60, ping=90),
    prog("One Zap One Echo", "Ray Zap", esend=65, etime=D4, efb=72, ping=80),
    prog("Stepper Guns", "Machine Gun", esend=35, etime=D8, efb=40, speaker="Transistor", decay=-20),
    prog("Look Out Below", "Bomb Drop", esend=45, etime=D4, efb=60, spring=45, sdecay=3.0, speaker="Scoop Bin", decay=20),
    prog("Visitors", "Saucer", dwave="Sine", dto="Pitch", drate=0.3, damt=20, esend=40, efb=60, ping=100, spring=30),
    prog("Ring Panic", "Ring Scream", drive=45, esend=30, etime=D16D, efb=45),
    prog("Jungle Bird", "Bird Call", esend=55, etime=D8D, efb=66, ping=90, spring=28, elow=350),
    prog("Alarm In The Bin", "Alarm Buzz", speaker="Scoop Bin", drive=40, esend=25, etime=D8, efb=30),
    prog("Here It Comes", "Riser", esend=40, etime=D8D, efb=55, rfilter=30, decay=25),
    prog("Harbour Fog", "Foghorn", spring=50, sdecay=3.5, speaker="Scoop Bin", esend=30, etime=D4, efb=45, cutoff=60),
    prog("Whistle Posse", "Yard Whistle", esend=40, etime=D8, efb=50, spring=22),
    prog("Echo Location", "Sonar Ping", esend=62, etime=D4, efb=72, ping=100, spring=30),
    prog("Lights Out", "Power Down", esend=50, etime=D8D, efb=62, drive=30),
    prog("Rewind That Tune", "Tape Spin", repeat=0, esend=35, etime=D16, efb=40, speaker="Megaphone"),
    prog("Thunder Sound", "Thunder", spring=55, sdecay=3.5, esend=40, etime=D4, efb=55, speaker="Scoop Bin", elow=80),
    prog("Pocket Toy", "Toy Patrol", toystep=2, speaker="Transistor", esend=30, etime=D8, efb=35),
    prog("Arcade Stairs", "Toy Patrol", shape="Toy Steps", rate=35, toystep=3, depth=150, esend=45, efb=50),
    prog("Belly Of The Horn", "Low Horn", speaker="Scoop Bin", esend=35, etime=D4, efb=50, spring=35, o2det=14),
    # ---- megaphone and speaker ----
    prog("Street Megaphone", "Patrol Wail", speaker="Megaphone", esend=30, etime=D16D, efb=35, rate=20),
    prog("Pirate Transmitter", "Classic Wail", speaker="Transistor", noise=8, ntone=75, drive=45, esend=40, efb=55, elow=500, ehigh=2500),
    prog("Horn Section", "Two Tone", speaker="Horn", o2level=45, o2int=5, esend=25, efb=30, spring=30),
    prog("Bass Bin Shake", "Deep Dive", speaker="Scoop Bin", pitch=-12, rate=-25, drive=40, esend=35, etime=D4, efb=60, ehigh=1500, elow=60),
    # ---- big knob ----
    prog("Thin Through The Desk", "Classic Wail", big="1 kHz", esend=55, etime=D8D, efb=70, spring=35),
    prog("Up In The Roof", "Fast Whoop", big="2.5 kHz", esend=60, etime=D8, efb=74, ping=100, spring=40),
    prog("Telephone Siren", "Hi-Lo", big="650 Hz", cutoff=65, esend=45, efb=55, speaker="Transistor"),
    # ---- self-running ----
    prog("Version Machine", "Classic Wail", repeat=34, shot=18, stime=-20, esend=45, efb=62, etime=D8D),
    prog("Skank Laser", "Laser", lsync="1/4", esend=55, etime=D8D, efb=62, ping=80),
    prog("Half Step Hi-Lo", "Hi-Lo", lsync="1/2", depth=18, esend=40, etime=D8D, efb=58, spring=25),
    prog("Bar Long Sweep", "Riser", lsync="1 Bar", shape="Triangle", depth=200, esend=45, etime=D4, efb=55),
    prog("Sixteenth Chatter", "Test Beeps", lsync="1/16", esend=45, etime=D8D, efb=65, ping=100, restart="Off"),
    prog("Never The Same", "Classic Wail", dwave="Random", dto="Rate", drate=0.7, damt=60, esend=48, efb=60, ping=60),
    prog("Drifting Ship", "Sine Wobble", dwave="Triangle", dto="Depth", drate=0.15, damt=80, spring=40, esend=40, etime=D4, efb=62),
    # ---- pads and latch ----
    prog("Sixteen Sirens", "Classic Wail", keys="Sirens", esend=40, efb=55, spring=25),
    prog("Sixteen More Sirens", "Machine Gun", keys="Sirens", esend=40, etime=D8D, efb=55, spring=25),
    prog("Latch And Walk Off", "Patrol Wail", trig="Latch", rate=-10, esend=40, etime=D4, efb=62, spring=30),
    prog("Chord Sirens", "Sine Wobble", voices="Stack 4", rate=-20, depth=50, decay=25, esend=45, efb=60, spring=30, width=140, ping=80),
    prog("Choir Of Horns", "Foghorn", voices="Stack 4", tone="Triangle", cutoff=75, decay=20, spring=50, sdecay=3.0, esend=30, efb=45),
    # ---- tone tricks ----
    prog("Round And Warm", "Classic Wail", tone="Round", esend=45, efb=55, spring=28),
    prog("Triangle Sunset", "Patrol Wail", tone="Triangle", rate=-30, o2level=30, o2int=12, esend=45, etime=D4, efb=60, spring=35),
    prog("Chip Away", "Fast Whoop", tone="Toy Chip", toystep=4, depth=160, esend=38, etime=D8, efb=45),
    prog("Metal Sweep", "Classic Wail", tone="Ring", colour=35, esend=40, efb=55, reso=40),
    prog("Battery Running Out", "Patrol Yelp", sag=-80, rate=-25, pitch=-5, drive=50, speaker="Transistor", esend=35, efb=45, wow=80),
    prog("Squelch Box", "Fall Chirp", reso=80, cutoff=55, esend=45, etime=D16D, efb=55),
    prog("Worn Out Tape", "Classic Wail", wow=90, flutter=75, ehigh=1900, elow=300, esat=85, esend=60, efb=72),
    prog("Edge Of Howl", "Fast Whoop", esend=40, efb=96, ehigh=2400, elow=350, spring=30),
    prog("Slow Brass Fanfare", "Riser", speaker="Horn", depth=140, rate=-30, o2level=40, o2int=12, esend=40, etime=D4, efb=55),
    prog("Dry As A Board", "Classic Wail", esend=0, spring=0, drive=25, speaker="Horn"),
]


def main():
    levels_file = root / "tools/bank_levels.json"
    levels = json.loads(levels_file.read_text()) if levels_file.exists() else {}
    if "--level" in sys.argv:
        import math
        for line in [l for f in sorted((root / "build").glob("levels[0-3].txt")) for l in f.read_text().splitlines()]:
            parts = line.split("\t")
            if len(parts) < 5 or parts[0] != "LEVEL":
                continue
            name, rms, peak, loud = parts[1], float(parts[2]), float(parts[3]), float(parts[4])
            now = levels.get(name, panel.params[0][2])
            step = TARGET_DB - rms
            step = min(step, 20 * math.log10(PEAK_MAX / max(peak, 1e-6)), FLOOR_PEAK_DB + 2.0 - loud)
            levels[name] = round(max(-34.0, min(6.0, now + step)), 1)
        levels_file.write_text(json.dumps(levels, indent=1) + "\n")
    names = [n for n, _ in PROGRAMS]
    assert len(set(names)) == len(names), names
    out = ["// Written by tools/bank.py: do not edit.", "#pragma once", '#include "sz_params.h"', "namespace sz {",
           "struct BankValue { int id; float value; };", "struct BankProgram { const char* name; int count; BankValue values[32]; };",
           "static const BankProgram factoryBank[] = {"]
    for name, v in PROGRAMS:
        v = dict(v)
        if name in levels:
            v["volume"] = levels[name]
        for k, x in v.items():
            _, _, _, lo, hi, _, _, _, _ = panel.params[panel.ID[k]]
            assert lo <= x <= hi, (name, k, x)
        assert len(v) <= 32 and len(name) <= 24, name
        items = ", ".join("{k%s, %gf}" % (k, x) if isinstance(x, float) and x != int(x) else "{k%s, %d}" % (k, x)
                          for k, x in v.items())
        out.append('    {"%s", %d, {%s}},' % (name, len(v), items))
    out += ["};", "}"]
    (root / "src/sz_bank.h").write_text("\n".join(out) + "\n")
    print("bank: %d programs%s" % (len(PROGRAMS), "" if levels else " (not levelled yet)"))


if __name__ == "__main__":
    main()

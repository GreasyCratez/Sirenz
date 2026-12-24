"""panel_geom.py - where everything sits on Sirenz's seven pages, in final screen pixels (1280 x 628).

The print painter (panel_paint.py), the Blender bakes (render_plates.py) and the skin (make_skin.py) all read this one
file, so the art, the hardware and the touch areas cannot drift apart. The bake's camera is orthographic and tilted
TILT degrees, so a point of the panel's top lands exactly where it is written here; only things that stand up shift
upwards, by height * sin(TILT) * PPU pixels.

The instrument: a satin bottle-green panel with cream print between birch-ply speaker-box cheeks with black metal
corners; black knobs with chrome collars; dark glass read-outs. PLAY has a sound-system stack (a beacon on top, a big
speaker cone, a horn), a touch pad and six arcade buttons.
"""
import math
import os

import panel

W, H = 1280, 628
PPU = 100.0
TILT = 15.0
CT = math.cos(math.radians(TILT))
PANEL_Z = 0.42
CHEEK = 36
KNOB = (0.33, 0.37)
CAP = 0.56
SWEEP = 270.0

HEADER_Y = 32
RULE_Y = 57
COL_TOP, COL_BOT = 64, 620
TAB_H = 26
ROW0, PITCH, CELL_H = 98, 129, 124
WIN_H = 42

# ---- colours (RGB) ---------------------------------------------------------------------------------------------------
GREEN = (44, 84, 62)              # the panel as painted: satin bottle green
INK = (240, 232, 204)             # print: cream
SOFT = (204, 212, 184)            # notes, the page's description
RULE = (112, 150, 124)            # thin lines
TAB = (232, 221, 186)             # a column's title tab: cream
TAB_TEXT = (26, 50, 38)
GOLD = (226, 178, 70)             # lamps and tabs of the echo
RED = (196, 52, 40)
ACCENT = (228, 176, 66)           # the focus outline; the middle of a two-way knob
WARM = (250, 240, 214)            # live text on dark glass


def columns_x(page):
    return (728, 250, 8) if page == "PLAY" else (44, 292, 8)


def cell_rect(page, c, r):
    x0, w, gap = columns_x(page)
    x = x0 + (w + gap) * c
    return (x + 5, ROW0 + PITCH * r, x + w - 5, ROW0 + PITCH * r + CELL_H)


def parts(cell):
    x0, y0, x1, y1 = cell
    return dict(knob=(x0 + 50, y0 + 66), name=(x0 + 100, y0 + 36), window=(x0 + 96, y0 + 56, x1 - 6, y0 + 56 + WIN_H))


# ---- PLAY's left side ------------------------------------------------------------------------------------------------
LIVE_FRAME = (44, COL_TOP, 720, COL_BOT)
STACK = (56, 98, 326, 610)                  # the speaker box
BEACON_C, BEACON_R = (191, 148), 36         # the dome's centre and radius
CONE_C, CONE_R = (191, 334), 112
HORN_C, HORN_R = (191, 535), 56
CONE_BOX = (CONE_C[0] - 118, CONE_C[1] - 118, 236, 236)      # the film strip's place: x, y, w, h
BEACON_BOX = (BEACON_C[0] - 62, BEACON_C[1] - 48, 124, 96)
PAD = (340, 100, 370, 296)                  # the dark screen: x, y, w, h
# The XYPad's own rect. The MPC puts the puck's centre on its edges (58 px puck), so it sits 30 px inside the screen.
PAD_TOUCH = (PAD[0] + 30, PAD[1] + 30, PAD[2] - 60, PAD[3] - 60)
# six arcade buttons: (touch cell x, y, w, h), the cap's centre, colour
_BW, _BH, _BX, _BY = 120, 101, (340, 465, 590), (408, 511)
BUTTONS = []
for _i, (_cap, _col) in enumerate([("SIREN", (206, 40, 32)), ("SHOT", (232, 160, 30)), ("THROW", (48, 158, 80)),
                                   ("CUT", (224, 220, 206)), ("HOWL", (232, 160, 30)), ("KICK", (224, 220, 206))]):
    _x, _y = _BX[_i % 3], _BY[_i // 3]
    BUTTONS.append(dict(id=panel.KEYS6[_i][0], name=_cap, rect=(_x, _y, _BW, _BH), c=(_x + _BW // 2, _y + 40), colour=_col))
BUTTON_R = 32

# ---- what is on each page -------------------------------------------------------------------------------------------
PAGES = [t[0] for t in panel.TABS]
SUBTITLE = {
    "PLAY": "dub siren",
    "TONE": "oscillators, noise, filter and speaker",
    "SWEEP": "the slow wave that bends the pitch",
    "SHOT": "a throw of the pitch, and letting go",
    "ECHO": "tape echo, with its own hands",
    "SPACE": "spring tank and output",
    "KEYS": "keys, pads, wheel and pressure",
}
NOTES = {
    "SHOT": [(2, "LASERS AND BOMBS", ["Shot Amount up and a short time is a laser. A long time downwards is a falling bomb.",
                                      "Repeat fires the shot over and over: a machine."]),
             (3, "LETTING GO", ["Decay makes the tail longer. Filter and Pitch Sweep move it while it dies.",
                                "The SHOT button on PLAY fires without a key."])],
    "SPACE": [(2, "THE DUB MOVE", ["Play a short burst, hold THROW, let go and leave the echo to ring.",
                                   "CUT mutes the siren and keeps the echo.",
                                   "HOWL pushes the tape until it sings on its own."]),
              (3, "THE BIG KNOB", ["A stepped high-pass on everything, 18 dB an octave, 70 Hz to 7.5 kHz.",
                                   "Ride it up into a breakdown, then drop it Off."])],
    "KEYS": [(2, "SIXTEEN SIRENS", ["Keys on Sirens: the sixteen pads (notes 36 to 51) play sixteen cards, from the half that Siren is in.",
                                    "Other keys play pitch. Middle C is the card's own note."]),
             (3, "HOLD OR LATCH", ["Latch: a key starts the siren, the same key stops it.",
                                   "Mono keeps one siren at a time. Stack 4 lets a chord sing."])],
}
NOTE_SIZE, NOTE_PITCH, NOTE_GAP = 22, 29, 16
PREFIX = ("Spring ", "Kick ", "Drift ", "Echo ")
NAMES = {"card": "SIREN", "esend": "SEND", "etime": "TIME", "efb": "FEEDBACK", "big": "BIG KNOB", "colour": "COLOUR", "sag": "BATTERY",
         "o2level": "LEVEL", "o2int": "INTERVAL", "o2det": "DETUNE", "drift": "JITTER", "noise": "AMOUNT", "ndecay": "DECAY", "ntone": "TONE",
         "toystep": "TOY STEP", "reso": "RESO", "direct": "DIRECTION", "lsync": "SYNC", "disch": "DISCHARGE", "dwave": "WAVE", "dto": "TO",
         "drate": "RATE", "damt": "AMOUNT", "first": "1ST SWEEP", "pdepth": "PAD RANGE", "shot": "AMOUNT", "stime": "TIME", "scurve": "CURVE",
         "rfilter": "FILTER", "rpitch": "PITCH", "velocity": "VELOCITY", "esync": "TIME MODE", "elow": "LOW CUT", "ehigh": "HIGH CUT",
         "head2": "2ND HEAD", "ping": "PING", "ereturn": "LEVEL", "esat": "DRIVE", "throwlv": "THROW", "howlpush": "HOWL", "eglide": "GLIDE",
         "spring": "AMOUNT", "sdecay": "DECAY", "stone": "TONE", "kickl": "KICK", "after": "PRESSURE", "wheel": "MOD WHEEL", "tune": "FINE",
         "trans": "TRANSPOSE", "lbeacon": "", "o2": ""}


def short(i, caption=""):
    pid, name = panel.params[i][:2]
    if pid in NAMES:
        return NAMES[pid]
    for pre in PREFIX:
        if name.startswith(pre) and len(name) > len(pre):
            name = name[len(pre):]
            break
    return name.upper()


def columns(page):
    x0, w, gap = columns_x(page)
    out = []
    for c, (caption, ids) in enumerate(panel.pages[page]):
        x = x0 + (w + gap) * c
        out.append((caption, (x, COL_TOP, x + w, COL_BOT), [(i, cell_rect(page, c, r)) for r, i in enumerate(ids)]))
    return out


def cells(page):
    return [(i, q, short(i, caption)) for caption, _, col in columns(page) for i, q in col]


def notes(page):
    x0, w, gap = columns_x(page)
    out = []
    for c, title, paragraphs in NOTES.get(page, []):
        assert c >= len(panel.pages[page]), "notes go in a spare column"
        x = x0 + (w + gap) * c
        out.append(((x, COL_TOP, x + w, COL_BOT), title, x + 18, COL_TOP + 62, w - 34, paragraphs))
    return out


def plate(page, kind="plate"):
    return "%s_%s.png" % (kind, page.lower())


CHASSIS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "chassis")

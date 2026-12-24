"""One ordered contract for Sirenz: the parameter list (order and ids are permanent once released), the page and Q-Link
column of each parameter, and src/sz_params.h for the engine. tools/make_skin.py imports it to draw the skin.

    python tools/panel.py        writes src/sz_params.h and refreshes plugin.json
"""
import json, pathlib

VERSION = "0.1.0"
UID = "Srnz"
DESCRIPTION = ("Dub siren synthesizer: thirty-two siren cards from wails and whoops to lasers, bombs and foghorns, with a siren on the "
               "pads, a tape echo you can push into a howl, a spring tank, a stepped high-pass Big Knob, five speaker types and six "
               "big performance keys with a touch pad on the screen.")
root = pathlib.Path(__file__).resolve().parents[1]

# 32 cards (src/sz_cards.h has them in this order). Two halves of sixteen: the pads play one half.
CARDS = ["Classic Wail", "Fast Whoop", "Fall Chirp", "Hi-Lo", "Patrol Wail", "Patrol Yelp", "Two Tone", "Engine Bell",
         "Air Raid", "Sine Wobble", "Deep Dive", "Test Beeps", "Morse Tap", "Bubble", "Laser", "Ray Zap",
         "Machine Gun", "Bomb Drop", "Saucer", "Ring Scream", "Bird Call", "Alarm Buzz", "Riser", "Foghorn",
         "Yard Whistle", "Double Whoop", "Sonar Ping", "Power Down", "Tape Spin", "Thunder", "Toy Patrol", "Low Horn"]
TONES = ["As Card", "555 Pulse", "Square", "Round", "Triangle", "Toy Chip", "Ring"]
SHAPES = ["As Card", "Hi-Lo", "Smooth", "Wail", "Up", "Down", "Triangle", "Sine", "Burst", "Toy Steps", "Off"]
DIRS = ["Normal", "Flipped"]
SYNCS = ["Free", "4 Bars", "2 Bars", "1 Bar", "1/2", "1/4", "1/4 T", "1/8", "1/8 T", "1/16", "1/32"]
SPEEDS = ["Slow", "Mid", "Fast"]
DWAVES = ["Off", "Sine", "Triangle", "Random"]
DDEST = ["Rate", "Depth", "Pitch"]
SPEAKERS = ["Direct", "Horn", "Scoop Bin", "Transistor", "Megaphone"]
BIGKNOB = ["Off", "70 Hz", "110 Hz", "170 Hz", "260 Hz", "410 Hz", "650 Hz", "1 kHz", "1.6 kHz", "2.5 kHz", "4 kHz", "7.5 kHz"]
ESYNC = ["Free", "Synced"]
KEYMODES = ["Pitch", "Sirens"]
TRIG = ["Hold", "Latch"]
VOICES = ["Mono", "Stack 4"]
WHEELS = ["Rate", "Depth", "Pitch", "Echo Send", "Feedback", "Big Knob", "Off"]
TOUCHES = ["Throw", "Rate", "Depth", "Howl", "Off"]
OFFON = ["Off", "On"]

pages = {}      # page -> list of columns, each (caption, [parameter indices])
params = []     # (id, name, default, lo, hi, unit, kind, choices, decimals)
slots = []


def page(label):
    global cols
    cols = pages.setdefault(label, [])


def col(caption):
    global slots
    slots = []
    cols.append((caption, slots))


def add(id, name, val, lo=0, hi=100, unit="%", kind="float", choices=None, dec=0):
    slots.append(len(params))
    params.append((id, name, val, lo, hi, unit, kind, choices, dec))


def again(*ids):
    """parameters shown in a second place"""
    for id in ids:
        slots.append(("ref", id))


def both(id, name, val=0):
    add(id, name, val, -100, 100, "")


def choice(id, name, opts, index=0):
    add(id, name, index, 0, len(opts) - 1, "", "choice", opts)


def whole(id, name, val, lo, hi, unit=""):
    add(id, name, val, lo, hi, unit, "int")


# Parameter 0 is the master volume: the MPC nudges parameter 0 on every load. It is drawn on SPACE (OUT).
add("volume", "Volume", -6, -40, 6, "dB", dec=1)

page("PLAY")
col("SIREN")
choice("card", "Siren", CARDS, 0)
whole("pitch", "Pitch", 0, -24, 24, "st")
both("rate", "Rate")                                 # -100 = an eighth of the card's rate, +100 = eight times
add("depth", "Depth", 100, 0, 200)                   # how much of the card's sweep range
col("ECHO")
add("esend", "Echo Send", 35)
add("etime", "Echo Time", 62.5)                      # synced: a note length; free: 40 ms to 1.2 s
add("efb", "Feedback", 55, 0, 110)
choice("big", "Big Knob", BIGKNOB, 0)                # the stepped high-pass on everything

page("TONE")
col("TONE")
choice("tone", "Tone", TONES, 0)
both("colour", "Colour")                             # the pulse narrower or wider, the ring's second square further off
add("glide", "Glide", 0, 0, 100)
both("sag", "Battery")                               # + a tired battery: the pitch settles after every press, - none
col("SECOND")
add("o2level", "Osc 2", 0)
whole("o2int", "Interval", 7, -24, 24, "st")
add("o2det", "Detune", 7, -50, 50, "ct")
add("drift", "Jitter", 20)
col("NOISE")
add("noise", "Noise", 0)
add("ndecay", "Noise Decay", 50)                     # 50 = the card's own
add("ntone", "Noise Tone", 55)
add("toystep", "Toy Step", 2, 0.5, 6, "st", dec=1)   # how big the chip's pitch steps are
col("OUTPUT")
add("cutoff", "Cutoff", 90)
add("reso", "Resonance", 15)
add("drive", "Drive", 20)
choice("speaker", "Speaker", SPEAKERS, 0)

page("SWEEP")
col("SHAPE")
choice("shape", "Shape", SHAPES, 0)
choice("direct", "Direction", DIRS, 0)
choice("lsync", "Sweep Sync", SYNCS, 0)
choice("speed", "Speed", SPEEDS, 1)
col("CAPACITOR")
again("rate", "depth")
both("charge", "Charge")                             # longer or shorter rise of the Smooth shape
both("disch", "Discharge")
col("DRIFT")
choice("dwave", "Drift Wave", DWAVES, 0)
choice("dto", "Drift To", DDEST, 2)
add("drate", "Drift Rate", 0.2, 0.02, 8, "Hz", "log", dec=2)
add("damt", "Drift Amount", 25)
col("PRESS")
add("first", "First Sweep", 50)                      # the first sweep is longer: the capacitor starts empty
choice("restart", "Restart", OFFON, 1)
add("attack", "Attack", 2, 0, 100, "")
add("pdepth", "Pad Range", 24, 0, 36, "st")

page("SHOT")
col("SHOT")
whole("shot", "Shot Amount", 0, -48, 48, "st")       # added to the card's own shot
both("stime", "Shot Time")
both("scurve", "Shot Curve")
add("repeat", "Repeat", 0, 0, 100)                   # 0 = one shot only; then 0.5 to 16 a second
col("LET GO")
both("decay", "Decay")                               # shorter or longer than the card's
both("rfilter", "Filter Sweep")                      # the filter rises or falls while it dies
whole("rpitch", "Pitch Sweep", 0, -48, 48, "st")
add("velocity", "Velocity", 50)

page("ECHO")
col("ECHO")
again("esend", "etime", "efb")
choice("esync", "Time Mode", ESYNC, 1)
col("TAPE")
add("elow", "Low Cut", 200, 30, 1500, "Hz", "log")
add("ehigh", "High Cut", 3200, 800, 12000, "Hz", "log")
add("wow", "Wow", 30)
add("flutter", "Flutter", 30)
col("HEADS")
add("head2", "Second Head", 0)
add("ping", "Ping Width", 45)
add("ereturn", "Echo Level", 80)
add("esat", "Tape Drive", 40)
col("HANDS")
add("throwlv", "Throw Level", 100)
add("howlpush", "Howl Push", 40)
add("eglide", "Time Glide", 45)                      # how slowly a new time is reached: the pitch bends on the way
again("big")

page("SPACE")
col("SPRING")
add("spring", "Spring", 22)
add("sdecay", "Spring Decay", 2.2, 1.0, 4.0, "s", dec=1)
add("stone", "Spring Tone", 55)
add("kickl", "Kick Level", 60)
col("OUT")
again("speaker", "big")
add("width", "Width", 100, 0, 150)
again("volume")

page("KEYS")
col("KEYS")
choice("keys", "Keys", KEYMODES, 0)
choice("trig", "Trigger", TRIG, 0)
choice("voices", "Voices", VOICES, 0)
whole("bend", "Bend", 12, 0, 24, "st")
col("TOUCH")
choice("wheel", "Mod Wheel", WHEELS, 0)
choice("after", "Aftertouch", TOUCHES, 0)
whole("trans", "Transpose", 0, -24, 24, "st")
add("tune", "Fine Tune", 0, -100, 100, "ct")

# ---- performance keys on the PLAY page: parameters, drawn as six big buttons, not on a Q-Link ------------------------
page("LIVE")
col("LIVE")
KEYS6 = [("b_siren", "Siren Key"), ("b_shot", "Shot Key"), ("b_throw", "Throw Key"), ("b_cut", "Cut Key"), ("b_howl", "Howl Key"), ("b_kick", "Kick Key")]
for _i, _n in KEYS6:
    choice(_i, _n, OFFON, 0)
# Screen parameters. Not on a Q-Link, not automatable, no text. The finger sets the first two; the engine sets the pictures.
CONE_STEPS, BEACON_STEPS = 8, 16
add("padx", "Pad Pitch", 0.5, 0, 1, "", dec=4)
add("pady", "Pad Rate", 0, 0, 1, "", dec=4)
add("lcone", "Cone", 0, 0, 1, "")
add("lbeacon", "Beacon", 0, 0, 1, "")

ID = {p[0]: i for i, p in enumerate(params)}
for _cols in pages.values():
    for _, s in _cols:
        s[:] = [ID[x[1]] if isinstance(x, tuple) else x for x in s]
del pages["LIVE"]
BUTTONS = ID["b_siren"]       # first of the six keys
SOUND = ID["b_siren"]         # everything from here on is played or shown, not part of a sound
TABS = [("PLAY", 0, 0), ("TONE", 1, 0), ("SWEEP", 2, 0), ("SHOT", 3, 0), ("ECHO", 4, 0), ("SPACE", 4, 1), ("KEYS", 5, 0)]


def generate():
    p = {"name": "Sirenz", "manufacturer": "GreasyCratez", "author": "GreasyCratez", "version": VERSION, "sdk-version": "1.2", "format": "vst2",
         "kind": "instrument", "uid": UID, "numInputs": 0, "numOutputs": 2, "category": "Synth",
         "file32": "VST/sirenz-arm32.so", "file64": "VST/sirenz-arm64.so", "description": DESCRIPTION,
         "url": "https://greasy.wtf/cratez", "license": "MIT"}
    (root / "plugin.json").write_text(json.dumps(p, indent=2) + "\n")
    src = ["// Written by tools/panel.py: do not edit. The order and the ids are permanent.", "#pragma once",
           '#include "mpc_plugin.h"', "namespace sz {", "enum Param { " + ", ".join("k" + a[0] for a in params) + ", Count };",
           "constexpr int kSound = k%s, kConeSteps = %d, kBeaconSteps = %d, kCards = %d;" % (params[SOUND][0], CONE_STEPS, BEACON_STEPS, len(CARDS)),
           "inline mpc::Param descriptor(int i) {", "    switch (i) {"]
    for i, (id, name, v, lo, hi, u, k, c, dec) in enumerate(params):
        a = '%s,%s,%s,""' % (lo, hi, v)              # the unit is part of the value's text, so no host shows it twice
        if k in ("float", "log"):
            a += ",%d" % dec
        if k == "choice":
            a = "{" + ",".join(json.dumps(t) for t in c) + "}," + str(v)
        src.append('    case %d: return mpc::%sParam("%s","%s",%s);' % (i, k, id, name, a))
    (root / "src/sz_params.h").write_text("\n".join(src + ["    default: return {};", "    }", "}",
        "constexpr const char* unitOf[] = {" + ",".join('"%s"' % p[5] for p in params) + "};", "}"]) + "\n")
    print("panel: %d parameters (%d sound), %d pages" % (len(params), SOUND, len(TABS)))


if __name__ == "__main__":
    generate()

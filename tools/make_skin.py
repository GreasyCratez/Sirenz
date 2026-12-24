"""Sirenz's skin: the live parts on top of the rendered instrument.

    python tools/make_skin.py build/params.json skins --preview docs/skin-preview

The pages are 3D plates baked once with Blender (tools/panel_paint.py, then tools/render_plates.py -> tools/chassis/,
checked in). This script needs only Pillow + NumPy and writes skins/ (TUI.json, Q-Links.json, PNGs):

  knobs      the plate holds the knob; one film strip holds its engraved pointer
  read-outs  the plate holds the dark glass; the live value is a warm white Label on it
  the cone   PLAY: the speaker pushes out with the level (a film strip on a display parameter)
  beacon     the amber lamp turns at the sweep rate (another)
  keys       six arcade buttons, cut from two bakes of the page (at rest, pressed and lit)
  touch pad  an XYPad that springs back when the finger lifts (ResetOnGestureEnd): the siren plays while touched

Six function keys, every page in vertical Q-Link columns; the page lists and the parameter order come from
tools/panel.py, every position from tools/panel_geom.py.
"""
import argparse
import json
import math
import os
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter
import numpy as np

here = Path(__file__).resolve().parent
sdk = Path(os.getenv("MPC_SDK", here.parents[2]))
sys.path.insert(0, str(sdk / "tools"))
from gen_ui import (  # noqa: E402
    Obj, obj, entry, component_definition as comp, action, button_data,
    knob_filmstrip_data, overlay_component, knob_overlay_data, dump_json,
)
import art, gc_mark, panel  # noqa: E402  # gc_mark prints the Greasy.wtf mark via panel_paint.py
import panel_geom as G  # noqa: E402
from knob_indent_line import indent_line_strip  # noqa: E402

ap = argparse.ArgumentParser()
ap.add_argument("params", type=Path)
ap.add_argument("out", type=Path)
ap.add_argument("--preview", type=Path, required=True)
args = ap.parse_args()
for path in (args.out, args.preview):
    path.mkdir(parents=True, exist_ok=True)

P = json.loads(args.params.read_text(encoding="utf-8"))["params"]
assert len(P) == len(panel.params) and all(p["name"] == q[1] for p, q in zip(P, panel.params)), \
    "tools/panel.py and %s disagree" % args.params

ID = panel.ID
CHASSIS = here / "chassis"
PTR = json.loads((CHASSIS / "pointer.json").read_text(encoding="utf-8"))

WARM = G.WARM
FOCUS = G.ACCENT
KNOB_BOX = 72                     # the pointer strip's frame: the whole knob is the drag area
POINTER_FRAMES = 101
VALUE_SIZE = 28



def handle(i): return "Parameter %d" % i
def rect(*v): return " ".join(str(int(round(x))) for x in v)
def argb(c): return "ff%02x%02x%02x" % tuple(c[:3])
def norm(i): return P[i]["default"]          # the previews show the plugin at rest, as it loads


assets = {}
defs = {"knob overlay": overlay_component("KnobOverlay", knob_overlay_data(False), "ff0e1a14")}
tabs, links, touch = [], [], []
ACTS = [
    action("Mouse Down", "Q-Link", "Data", ""),
    action("Double Click", "Show Overlay", "Data", "knob overlay"),
    action("Enter Pressed", "Show Overlay", "Data", "knob overlay"),
]


def asset(name, make):
    if name not in assets:
        assets[name] = make()
    return name


def frame_of(name, frames, v):
    im = assets[name]
    h = im.height // frames
    f = min(frames - 1, max(0, int(round(v * (frames - 1)))))
    return im.crop((0, f * h, im.width, (f + 1) * h))


def shown(i):
    """Preview only: what the MPC's value label shows. That is the engine's value text alone; the MPC does not add
    the parameter's unit field (SDK docs/host-contract.md), so a unit has to be in the text itself."""
    return P[i]["display"]


def value_label(col, size, just="left"):
    return obj(
        ("version", 1),
        ("textStyle", obj(
            ("version", 1),
            ("font", obj(("version", 1), ("name", "Titillium Web"), ("style", "SemiBold"), ("height", float(size)))),
            ("colour", argb(col)),
            ("justification", just + " verticallyCentred"),
            ("case", "Original"),
        )),
        ("type", "Value"),
        ("handleName", "Data"),
    )


def focus(w, h, col):
    return entry(
        "focus", "Focus",
        obj(("version", 1), ("backgroundColour", "10ffffff"), ("outlineColour", argb(col)),
            ("backgroundInset", 1.0), ("outlineThickness", 2.0)),
        rect(0, 0, w, h), "No", "Show", "WhenFocussed",
    )


def film(file, frames):
    return Obj([("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", file), ("numFrames", frames), ("handleName", "Data")])


def pointer_strip(paint=(250, 244, 230)):
    """The cap's cream line, turning in the plate's own tilt. One strip serves every knob: the camera is orthographic."""
    c = KNOB_BOX / 2.0
    return indent_line_strip(
        KNOB_BOX, POINTER_FRAMES, (c, c + PTR["dy"]), (PTR["rx"], 0), (0, -PTR["ry"]),
        sweep=G.SWEEP, rho=(0.16, 0.95), width=0.19, depth=1.0, paint=paint,
    )


def live_text(x, y, w, h, s, size, col):
    """Preview only: roughly what the MPC's own value label will show."""
    ImageDraw.Draw(fg).text((x, y + h / 2.0), s, font=art.font(int(round(size * 0.72)), "bold"), fill=col, anchor="lm")


def cell(i, q):
    """One knob with its live value: the whole cell selects its Q-Link column, the knob's own box turns it."""
    x0, y0, x1, y1 = q
    w, h = x1 - x0, y1 - y0
    p = G.parts(q)
    kx, ky = p["knob"]
    wx0, wy0, wx1, wy1 = p["window"]
    file = asset("pointer.png", pointer_strip)
    text_w = wx1 - wx0 - 12
    key = "cell %d %d" % (w, text_w)
    if key not in defs:
        defs[key] = comp(
            ACTS,
            [
                focus(w, h, FOCUS),
                entry("knob", "Knob", knob_filmstrip_data(file, POINTER_FRAMES),
                      rect(kx - x0 - KNOB_BOX / 2, ky - y0 - KNOB_BOX / 2, KNOB_BOX, KNOB_BOX), "No", "Show", "Always"),
                entry("value", "Label", value_label(WARM, VALUE_SIZE), rect(wx0 - x0 + 9, wy0 - y0, text_w, wy1 - wy0), "No", "Show", "Always"),
            ],
            "00000000",
        )
    kids.append(entry(P[i]["name"], key, obj(("version", 1), ("handleName", "Data")),
                      rect(x0, y0, w, h), "Yes", "Hide", "Always", remap=[("Data", handle(i))]))
    touch.append((len(tabs), P[i]["name"], x0, y0, w, h))
    s = shown(i)
    assert art.font(int(round(VALUE_SIZE * 0.72)), "bold").getlength(s) <= text_w, "value too wide: %s" % s
    live_text(wx0 + 9, wy0, text_w, wy1 - wy0, s, VALUE_SIZE, WARM)
    fg.alpha_composite(frame_of(file, POINTER_FRAMES, norm(i)), (int(kx - KNOB_BOX / 2), int(ky - KNOB_BOX / 2)))


def film_add(name, strip, frames, rect_, i):
    assets[name] = strip
    x, y, w, h = rect_
    kids.append(entry(name[:-4], "Image", film(name, frames), rect(x, y, w, h), "No", "Hide", "Always", remap=[("Data", handle(i))]))
    fg.paste(frame_of(name, frames, norm(i)).convert("RGBA"), (x, y))


def cone_strip(plate):
    """the speaker pushing out: the middle of the baked cone, magnified a little more with every frame"""
    x, y, w, h = G.CONE_BOX
    src = np.asarray(plate.crop((x, y, x + w, y + h)).convert("RGB"), np.float32)
    cx, cy, R = G.CONE_C[0] - x, G.CONE_C[1] - y, G.CONE_R
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    dx, dy = xx - cx, (yy - cy) / G.CT
    r = np.sqrt(dx * dx + dy * dy)
    n = panel.CONE_STEPS
    strip = Image.new("RGB", (w, h * n))
    for k in range(n):
        u = k / (n - 1)
        fade = np.clip((R - 8 - r) / 40.0, 0, 1)
        s = 1 + 0.11 * u * fade
        sx, sy = np.clip(cx + (xx - cx) / s, 0, w - 1.001), np.clip(cy + (yy - cy) / s, 0, h - 1.001)
        ix, iy = sx.astype(int), sy.astype(int)
        fx, fy = (sx - ix)[..., None], (sy - iy)[..., None]
        out = (src[iy, ix] * (1 - fx) * (1 - fy) + src[iy, ix + 1] * fx * (1 - fy) + src[iy + 1, ix] * (1 - fx) * fy + src[iy + 1, ix + 1] * fx * fy)
        lift = np.clip(1 - r / (R * 0.42), 0, 1)[..., None] * u * 26
        ring = np.exp(-((r - R * 0.55) / 9.0) ** 2)[..., None] * u * 17
        strip.paste(Image.fromarray(np.clip(out + lift + ring, 0, 255).astype("u1")), (0, h * k))
    return strip


def beacon_strip(plate):
    """the lamp going round inside the amber dome: dark at the back, bright when it faces you, a beam to the side"""
    x, y, w, h = G.BEACON_BOX
    src = np.asarray(plate.crop((x, y, x + w, y + h)).convert("RGB"), np.float32)
    cx, cy, r = G.BEACON_C[0] - x, G.BEACON_C[1] - y - 4, float(G.BEACON_R)
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    d = np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2)
    dome = np.clip((r * 0.95 - d) / 3.0, 0, 1)[..., None]
    n = panel.BEACON_STEPS
    strip = Image.new("RGB", (w, h * n))
    for k in range(n):
        out = src.copy()
        if k:
            a = math.pi + 2 * math.pi * k / n
            front = math.cos(a)
            sx = cx + math.sin(a) * r * 0.6
            glow = np.exp(-(((xx - sx) / 13.0) ** 2 + ((yy - cy) / 19.0) ** 2))[..., None]
            out += dome * glow * (0.55 + 0.45 * front) * np.array((60, 150, 120), np.float32) * 1.3
            out += dome * max(0.0, front) * np.array((26, 26, 14), np.float32)
            side = math.sin(a)
            reach = np.clip((xx - cx) * side, 0, None)
            beam = np.exp(-((yy - cy) / (4 + reach * 0.22)) ** 2) * np.clip((reach - r * 0.8) / 8, 0, 1) * np.exp(-reach / 40.0)
            out += (beam * abs(side) * (1 - dome[..., 0]))[..., None] * np.array((255, 196, 90), np.float32) * 0.9
        else:
            out = out * (1 - dome * 0.28)
        # nothing the lamp adds or takes may reach the box's edge, or it shows as a line
        edge = np.clip((np.minimum(np.minimum(xx, w - 1 - xx), np.minimum(yy, h - 1 - yy)) - 1) / 20.0, 0, 1)
        out = src + (out - src) * (edge * edge * (3 - 2 * edge))[..., None]
        strip.paste(Image.fromarray(np.clip(out, 0, 255).astype("u1")), (0, h * k))
    return strip


def puck(z=58, s=4):
    im = Image.new("RGBA", (z * s, z * s))
    d = ImageDraw.Draw(im)
    c = z * s / 2
    d.ellipse([c - 27 * s, c - 27 * s, c + 27 * s, c + 27 * s], outline=(240, 232, 204, 90), width=2 * s)
    d.ellipse([c - 17 * s, c - 17 * s, c + 17 * s, c + 17 * s], fill=(236, 226, 196, 255))
    d.ellipse([c - 9 * s, c - 9 * s, c + 9 * s, c + 9 * s], fill=(196, 52, 40, 255))
    d.ellipse([c - 6 * s, c - 7 * s, c - 1 * s, c - 3 * s], fill=(255, 214, 190, 230))
    return im.resize((z, z), Image.LANCZOS)


def live():
    plate = Image.open(CHASSIS / G.plate("PLAY")).convert("RGB")
    lit = Image.open(CHASSIS / G.plate("PLAY", "plate")[:-4].__add__("_lit.png")).convert("RGB")
    film_add("cone.png", cone_strip(plate), panel.CONE_STEPS, G.CONE_BOX, ID["lcone"])
    film_add("beacon.png", beacon_strip(plate), panel.BEACON_STEPS, G.BEACON_BOX, ID["lbeacon"])
    for b in G.BUTTONS:
        x, y, w, h = b["rect"]
        off, on = "key_%s_off.png" % b["name"].lower(), "key_%s_on.png" % b["name"].lower()
        assets[off], assets[on] = plate.crop((x, y, x + w, y + h)), lit.crop((x, y, x + w, y + h))
        i = ID[b["id"]]
        kids.append(entry(b["name"], "Button", button_data(on, off, 1, 1), rect(x, y, w, h), "No", "Show", "Always", remap=[("Data", handle(i))]))
        touch.append((len(tabs), b["name"], x, y, w, h))
        if norm(i) > 0.5:
            fg.paste(assets[on].convert("RGBA"), (x, y))
    x, y, w, h = G.PAD_TOUCH
    assets["puck.png"] = puck()
    ix, iy = ID["padx"], ID["pady"]
    kids.append(entry("touch pad", "XYPad", obj(("version", 1), ("xPositionHandle", "ResetOnGestureEnd/" + handle(ix)),
                      ("yPositionHandle", "ResetOnGestureEnd/" + handle(iy)), ("image", "puck.png")),
                      rect(x, y, w, h), "No", "Show", "Always"))
    touch.append((len(tabs), "touch pad", x, y, w, h))
    px, py = x + norm(ix) * w - 29, y + (1 - norm(iy)) * h - 29
    fg.alpha_composite(puck(), (int(round(px)), int(round(py))))


# ---- page plumbing -------------------------------------------------------------------------------------------
def begin(name):
    global bg, fg, kids
    bg = Image.open(CHASSIS / G.plate(name)).convert("RGBA")
    assert bg.size == (G.W, G.H)
    fg = Image.new("RGBA", bg.size)
    kids = []


def qmap(groups):
    q = {13 + c - 4 * r: v for c, col in enumerate(groups) for r, v in enumerate(col)}
    return Obj(("Q-Link %d" % n, q.get(n, -1)) for n in range(1, 17))


def finish(name, groups, boxes):
    num = len(tabs)
    _, key, sub = panel.TABS[num]
    assert panel.TABS[num][0] == name
    file = "page_%d.png" % num
    assets[file] = bg.convert("RGB")
    tabs.append(obj(
        ("version", 1),
        ("tabName", name),
        ("fnKeyIndex", key),
        ("fnKeySubIndex", sub),
        ("componentDefinition", comp([], kids, argb(G.GREEN), bg_image=file)),
        ("qlinkBoundsData", boxes),
    ))
    links.append(obj(("Tab", key + 1), ("SubTab", sub + 1), ("Bank Direction", "Column"), ("Q-Links", qmap(groups))))
    im = bg.copy()
    im.alpha_composite(fg)
    im.convert("RGB").save(args.preview / ("%d-%s.png" % (num + 1, name)))
    d = ImageDraw.Draw(im)
    for b in boxes:
        x, y, w, h = map(int, b.split())
        d.rounded_rectangle((x, y, x + w, y + h), 6, outline=(220, 60, 30), width=2)
    im.convert("RGB").save(args.preview / ("%d-%s (Q-Link frames).png" % (num + 1, name)))


def build_page(name):
    begin(name)
    if name == "PLAY":
        live()
    groups, boxes = [], []
    for caption, (fx0, fy0, fx1, fy1), col in G.columns(name):
        for i, q in col:
            cell(i, q)
        groups.append([i for i, _ in col])
        boxes.append(rect(fx0 + 3, G.ROW0 - 3, fx1 - fx0 - 6, G.PITCH * (len(col) - 1) + G.CELL_H + 6))
    finish(name, groups, boxes)


for name in G.PAGES:
    build_page(name)
art.tile_art().save(args.params.parent / "tile_art.png")

# The 16 knobs in the MPC's Program mode: PLAY's two columns as they stand, then the echo's tape and the siren's tone.
PROGRAM_MODE = [[panel.params[i][0] for i in ids] for _, ids in panel.pages["PLAY"]] + [["shape", "lsync", "shot", "repeat"], ["spring", "speaker", "decay", "volume"]]

# ---- checks ---------------------------------------------------------------------------------------------------
for a in range(len(touch)):
    for b in range(a + 1, len(touch)):
        ta, na, ax, ay, aw, ah = touch[a]
        tb, nb, bx, by, bw, bh = touch[b]
        if ta == tb and ax < bx + bw and bx < ax + aw and ay < by + bh and by < ay + ah:
            sys.exit("touch areas overlap on page %d: %s / %s" % (ta + 1, na, nb))
placed = {n for _, n, *_ in touch}
assert "touch pad" in placed
missing = [p[1] for p in panel.params[:panel.BUTTONS] if p[1] not in placed]
assert not missing, "not on any page: %s" % missing
assert len(tabs) == len(panel.TABS)

total = 0
for name, im in assets.items():
    im.save(args.out / name, optimize=True)
    if not name.startswith("page_"):
        total += im.width * im.height * 4
        if not name.startswith("key_"):
            print("  %-16s %4d x %-6d %5.2f MB" % (name, im.width, im.height, im.width * im.height * 4 / 1e6))
print("skin: %d images, film strips and pictures unpack to %.1f MB (pages %.1f MB)" %
      (len(assets), total / 1e6, len(tabs) * G.W * G.H * 4 / 1e6))

strings = [obj(("key", handle(p["index"])), ("value", p["choices"]))
           for p in P if p["choices"] and panel.params[p["index"]][6] == "choice"]
info = obj(("version", 1), ("type", "CompleteDescription"))
tui = obj(
    ("version", 1),
    ("componentDefinitions", obj(
        ("version", 2),
        ("importFiles", []),
        ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs.items()]),
    )),
    ("replacementStrings", strings),
    ("info", info),
    ("tabs", tabs),
)
q = obj(
    ("version", 4),
    ("info", info),
    ("Screen Mode Q-Links", obj(("version", 4), ("map", links))),
    ("Program Mode Q-Links", qmap([[ID[k] for k in col] for col in PROGRAM_MODE])),
)
for fn, data in (("TUI", obj(("pageData", tui))), ("Q-Links", q)):
    (args.out / (fn + ".json")).write_text(dump_json(data) + "\n", encoding="utf-8")

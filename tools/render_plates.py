"""Sirenz's panel, rendered in Blender 5.x (Cycles).

    python tools/panel_paint.py
    blender -b -P tools/render_plates.py -- --all [--draft]
    blender -b -P tools/render_plates.py -- --page PLAY [--page TONE ...] [--draft]

Writes tools/chassis/plate_<page>.png (draft_<page>.png with --draft), plate_play_lit.png (PLAY with the six arcade
buttons pressed and glowing: make_skin.py cuts each button from both) and chassis/pointer.json. The normal MPC build
never runs Blender; the plates are checked in.

A satin bottle-green panel with cream print between birch-ply cheeks with black metal corners; black knobs with chrome
collars; dark glass read-outs; on PLAY a sound-system stack (beacon, speaker cone, horn), a touch pad and six arcade
buttons. The camera is orthographic, tilted G.TILT degrees, so the skin needs no anchors. All geometry is original.
"""
import json
import math
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import panel  # noqa: E402
import panel_geom as G  # noqa: E402

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
DRAFT = "--draft" in ARGS
PAGES_TO_RENDER = G.PAGES if "--all" in ARGS else [b for a, b in zip(ARGS, ARGS[1:]) if a == "--page"]
OUT = TOOLS / "chassis"
T = math.radians(G.TILT)
ST, CT = math.sin(T), math.cos(T)
Z = G.PANEL_Z
KNOB_BODY, KNOB_TOP = (22, 23, 23), (36, 38, 37)
EXPOSURE = 0.38


def wx(px):
    return (px - G.W / 2.0) / G.PPU


def wy(py, z):
    return ((G.H / 2.0 - py) / G.PPU - z * ST) / CT


def srgb(c):
    return tuple(((v / 255.0) / 12.92) if v / 255.0 <= 0.04045 else (((v / 255.0) + 0.055) / 1.055) ** 2.4 for v in c)


def setup_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 48 if DRAFT else 192
    scene.cycles.use_denoising = True
    prefs = bpy.context.preferences.addons["cycles"].preferences
    for backend in ("OPTIX", "CUDA", "HIP", "METAL"):
        try:
            prefs.compute_device_type = backend
            prefs.refresh_devices()
            if any(dev.type == backend for dev in prefs.devices):
                for dev in prefs.devices:
                    dev.use = dev.type == backend
                scene.cycles.device = "GPU"
                break
        except (TypeError, RuntimeError):
            continue
    scene.render.resolution_x, scene.render.resolution_y = G.W, G.H
    scene.render.resolution_percentage = 100
    scene.render.image_settings.color_mode = "RGB"
    scene.world = bpy.data.worlds.new("Warm studio")
    scene.world.use_nodes = True
    scene.world.node_tree.nodes["Background"].inputs[0].default_value = (0.18, 0.17, 0.19, 1)
    scene.world.node_tree.nodes["Background"].inputs[1].default_value = 0.55
    scene.view_settings.view_transform = "Standard"
    scene.view_settings.look = "None"
    scene.view_settings.exposure = EXPOSURE
    return scene


def material(name, color, metal=0.0, rough=0.4, coat=0.0, spec=None):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    p = m.node_tree.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = (*color, 1)
    p.inputs["Metallic"].default_value = metal
    p.inputs["Roughness"].default_value = rough
    if coat:
        p.inputs["Coat Weight"].default_value = coat
        p.inputs["Coat Roughness"].default_value = 0.10
    if spec is not None:
        p.inputs["Specular IOR Level"].default_value = spec
    return m


def grain(m, scale, strength):
    nt = m.node_tree
    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = scale
    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = strength
    bump.inputs["Distance"].default_value = 0.01
    nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], nt.nodes["Principled BSDF"].inputs["Normal"])
    return m


def projected(m, picture, x0, y0, w, h, z, top_only=None, emit=0.0):
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    geo = nt.nodes.new("ShaderNodeNewGeometry")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (G.PPU / w, G.PPU * CT / h, 1)
    mp.inputs["Location"].default_value = ((G.W / 2.0 - x0) / w, 1.0 - (G.H / 2.0 - y0) / h + z * ST * G.PPU / h, 0)
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(str(OUT / picture))
    tex.extension = "EXTEND"
    tex.interpolation = "Cubic"
    nt.links.new(geo.outputs["Position"], mp.inputs["Vector"])
    nt.links.new(mp.outputs["Vector"], tex.inputs["Vector"])
    out = tex.outputs["Color"]
    if top_only is not None:
        sep = nt.nodes.new("ShaderNodeSeparateXYZ")
        top = nt.nodes.new("ShaderNodeMapRange")
        top.inputs["From Min"].default_value, top.inputs["From Max"].default_value = 0.55, 0.90
        mix = nt.nodes.new("ShaderNodeMix")
        mix.data_type = "RGBA"
        mix.inputs["A"].default_value = (*top_only, 1)
        nt.links.new(geo.outputs["Normal"], sep.inputs["Vector"])
        nt.links.new(sep.outputs["Z"], top.inputs["Value"])
        nt.links.new(top.outputs["Result"], mix.inputs["Factor"])
        nt.links.new(out, mix.inputs["B"])
        out = mix.outputs["Result"]
    nt.links.new(out, bsdf.inputs["Base Color"])
    if emit:
        nt.links.new(out, bsdf.inputs["Emission Color"])
        bsdf.inputs["Emission Strength"].default_value = emit
    return m


def finish(o, name, mat, bevel=0.0, segments=4):
    o.name = name
    o.data.materials.append(mat)
    if bevel:
        mod = o.modifiers.new("Rolled edge", "BEVEL")
        mod.width, mod.segments = bevel, segments
        normal = o.modifiers.new("Machined normals", "WEIGHTED_NORMAL")
        normal.keep_sharp = True
    return o


def box(name, loc, dims, mat, bevel=0.03, segments=4):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc)
    o = bpy.context.object
    o.dimensions = dims
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    return finish(o, name, mat, bevel, segments)


def slab(name, x0, y0, x1, y1, z1, h, mat, bevel=0.03, segments=4):
    ya, yb = wy(y0, z1), wy(y1, z1)
    return box(name, (wx((x0 + x1) / 2.0), (ya + yb) / 2.0, z1 - h / 2.0),
               ((x1 - x0) / G.PPU, ya - yb, h), mat, bevel, segments)


def lathe(scene, name, x, y, z0, profile, mat, flutes=0, depth=0.0, seg=200):
    bm = bmesh.new()
    loops = []
    for zf, rf, kw in profile:
        loop = []
        for i in range(seg):
            a = i * math.tau / seg
            g = (0.5 - 0.5 * math.cos(flutes * a)) ** 1.6 if flutes else 0.0
            r = rf * (1.0 - depth * kw * g)
            loop.append(bm.verts.new((r * math.cos(a), r * math.sin(a), zf)))
        loops.append(loop)
    for la, lb in zip(loops, loops[1:]):
        for i in range(seg):
            j = (i + 1) % seg
            bm.faces.new((la[i], la[j], lb[j], lb[i]))
    bm.faces.new(loops[-1])
    bm.faces.new(list(reversed(loops[0])))
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for f in me.polygons:
        f.use_smooth = len(f.vertices) == 4
    o = bpy.data.objects.new(name, me)
    o.location = (x, y, z0)
    scene.collection.objects.link(o)
    me.materials.append(mat)
    return o


def birch(name="Birch ply"):
    """pale birch faced plywood: long straight grain, a little darker in streaks"""
    m = material(name, (0.4, 0.25, 0.12), 0.0, 0.55, 0.0, 0.18)
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    geo, mp = nt.nodes.new("ShaderNodeNewGeometry"), nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (7.0, 0.35, 7.0)
    wave = nt.nodes.new("ShaderNodeTexWave")
    wave.wave_type, wave.bands_direction = "BANDS", "X"
    wave.inputs["Scale"].default_value = 0.9
    wave.inputs["Distortion"].default_value = 6.0
    wave.inputs["Detail"].default_value = 3.0
    fine = nt.nodes.new("ShaderNodeTexNoise")
    fine.inputs["Scale"].default_value, fine.inputs["Detail"].default_value = 22.0, 5.0
    add = nt.nodes.new("ShaderNodeMath")
    add.operation = "MULTIPLY_ADD"
    add.inputs[1].default_value = 0.4
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    e = ramp.color_ramp.elements
    e[0].position, e[0].color = 0.2, (*srgb((172, 128, 80)), 1)
    e[1].position, e[1].color = 1.0, (*srgb((224, 192, 140)), 1)
    mid = ramp.color_ramp.elements.new(0.6)
    mid.color = (*srgb((206, 168, 114)), 1)
    nt.links.new(geo.outputs["Position"], mp.inputs["Vector"])
    nt.links.new(mp.outputs["Vector"], wave.inputs["Vector"])
    nt.links.new(mp.outputs["Vector"], fine.inputs["Vector"])
    nt.links.new(fine.outputs["Fac"], add.inputs[0])
    nt.links.new(wave.outputs["Fac"], add.inputs[2])
    nt.links.new(add.outputs["Value"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], bsdf.inputs["Base Color"])
    return m


def render_page(page_name, lit=False, target=None):
    scene = setup_scene()
    PANEL = srgb(G.GREEN)
    black = material("Knob black", srgb(KNOB_BODY), 0.0, 0.40, 0.0, 0.35)
    captop = material("Knob cap", srgb(KNOB_TOP), 0.0, 0.46, 0.0, 0.28)
    chrome = material("Chrome", (0.80, 0.82, 0.84), 1.0, 0.16)
    collar = chrome
    bezel = material("Bezel", (0.016, 0.017, 0.016), 0.0, 0.42, 0.15)
    rim = material("Window rim", (0.006, 0.008, 0.007), 0.0, 0.28, 0.4)
    slot = material("Slot", (0.002, 0.002, 0.003), 0.0, 0.8)
    glass = material("Readout glass", (0.005, 0.007, 0.006), 0.0, 0.45, 0.0, 0.10)
    steel = material("Screw", (0.55, 0.56, 0.57), 1.0, 0.30)
    base = material("Chassis", (0.008, 0.010, 0.009), 0.0, 0.6)
    iron = material("Black metal", (0.012, 0.013, 0.013), 0.7, 0.34)

    R, KH = G.KNOB

    def knob(px, py):
        x, y = wx(px), wy(py, Z)
        h = KH
        lathe(scene, "Knob skirt", x, y, Z, [
            (0, 0.965 * R, 0), (0.03 * h, R, 0), (0.09 * h, R, 0),
            (0.13 * h, 0.95 * R, 0), (0.22 * h, 0.76 * R, 0), (0.24 * h, 0.70 * R, 0),
        ], black)
        lathe(scene, "Knob grip", x, y, Z, [
            (0.20 * h, 0.735 * R, 0), (0.25 * h, 0.735 * R, 1),
            (0.86 * h, 0.70 * R, 1), (0.90 * h, 0.695 * R, 0),
        ], black, flutes=40, depth=0.045, seg=360)
        lathe(scene, "Knob collar", x, y, Z, [
            (0.89 * h, 0.70 * R, 0), (0.95 * h, 0.70 * R, 0),
            (0.995 * h, 0.655 * R, 0), (1.0 * h, 0.60 * R, 0),
        ], collar)
        lathe(scene, "Knob cap", x, y, Z, [
            (0.99 * h, 0.61 * R, 0), (1.012 * h, 0.585 * R, 0),
            (1.008 * h, 0.40 * R, 0), (1.004 * h, 0.02 * R, 0),
        ], captop)

    def window(q):
        x0, y0, x1, y1 = q
        slab("Well", x0 - 2, y0 - 2, x1 + 2, y1 + 2, Z + 0.004, 0.02, slot, 0)
        slab("Glass", x0, y0, x1, y1, Z + 0.012, 0.02, glass, 0)
        w = 4
        for a in ((x0 - w, y0 - w, x1 + w, y0), (x0 - w, y1, x1 + w, y1 + w),
                  (x0 - w, y0 - w, x0, y1 + w), (x1, y0 - w, x1 + w, y1 + w)):
            slab("Rim", *a, Z + 0.045, 0.06, rim, 0.014, 3)

    def rod(name, a, b, r, mat, seg=20):
        """a round rod between two points of the scene"""
        a, b = Vector(a), Vector(b)
        bpy.ops.mesh.primitive_cylinder_add(radius=r, depth=(b - a).length, location=(a + b) / 2, vertices=seg)
        o = bpy.context.object
        o.rotation_euler = (b - a).to_track_quat("Z", "Y").to_euler()
        for f in o.data.polygons:
            f.use_smooth = len(f.vertices) == 4
        o.name = name
        o.data.materials.append(mat)
        return o

    def screw(px, py, r=0.075):
        x, y = wx(px), wy(py, Z)
        lathe(scene, "Screw", x, y, Z, [
            (0, r, 0), (0.02, r, 0), (0.035, 0.8 * r, 0), (0.04, 0.5 * r, 0), (0.04, 0.01, 0),
        ], steel, seg=48)
        box("Screw slot", (x, y, Z + 0.04), (1.5 * r, 0.22 * r, 0.02), slot, 0)

    def area(name, loc, power, color, size, height, aim=(0, 0, 0.3)):
        bpy.ops.object.light_add(type="AREA", location=loc)
        o = bpy.context.object
        o.name = name
        o.rotation_euler = (Vector(aim) - o.location).to_track_quat("-Z", "Y").to_euler()
        o.data.energy, o.data.color = power, color
        o.data.shape = "RECTANGLE"
        o.data.size, o.data.size_y = size, height


    def disc(name, px, py, z0, profile, mat, seg=96):
        lathe(scene, name, wx(px), wy(py, z0), z0, [(zf, rf / G.PPU, 0) for zf, rf in profile], mat, seg=seg)

    def torus(name, px, py, z, r_px, minor, mat):
        bpy.ops.mesh.primitive_torus_add(major_radius=r_px / G.PPU, minor_radius=minor, location=(wx(px), wy(py, z), z),
                                         major_segments=96, minor_segments=20)
        o = bpy.context.object
        for f in o.data.polygons:
            f.use_smooth = True
        o.name = name
        o.data.materials.append(mat)

    def corner(px, py, sx, sy, z):
        """a black metal corner: two flat arms and a screw in each"""
        slab("Corner a", min(px, px + sx * 46), min(py, py + sy * 16), max(px, px + sx * 46), max(py, py + sy * 16), z + 0.05, 0.08, iron, 0.02, 4)
        slab("Corner b", min(px, px + sx * 16), min(py, py + sy * 46), max(px, px + sx * 16), max(py, py + sy * 46), z + 0.05, 0.08, iron, 0.02, 4)
        for ox, oy in ((sx * 8, sy * 8), (sx * 36, sy * 8), (sx * 8, sy * 36)):
            lathe(scene, "Rivet", wx(px + ox), wy(py + oy, z + 0.05), z + 0.05, [(0, 0.045, 0), (0.02, 0.04, 0), (0.03, 0.02, 0), (0.031, 0.005, 0)], steel, seg=32)

    def the_stack():
        x0, y0, x1, y1 = G.STACK
        ply = birch("Cab ply")
        tolex = grain(material("Cab black", (0.010, 0.011, 0.011), 0.0, 0.55, 0.0, 0.2), 70.0, 0.08)
        slab("Cab ply", x0, y0, x1, y1, Z + 0.16, 0.20, ply, 0.03, 4)
        slab("Cab face", x0 + 10, y0 + 10, x1 - 10, y1 - 10, Z + 0.18, 0.04, tolex, 0.008, 3)
        for px, py, sx, sy in ((x0, y0, 1, 1), (x1, y0, -1, 1), (x0, y1, 1, -1), (x1, y1, -1, -1)):
            corner(px, py, sx, sy, Z + 0.17)
        top = Z + 0.19
        # the beacon: a black collar, a chrome lip and an amber glass dome with a lamp inside
        bx, by = G.BEACON_C
        r = G.BEACON_R
        disc("Beacon base", bx, by, top, [(0, r + 14), (0.10, r + 12), (0.14, r + 4), (0.141, 1)], black)
        torus("Beacon lip", bx, by, top + 0.13, r + 4, 0.04, chrome)
        amber = material("Amber glass", srgb((214, 130, 24)), 0.0, 0.10, 0.6)
        n = amber.node_tree.nodes["Principled BSDF"]
        n.inputs["Emission Color"].default_value = (*srgb((150, 76, 12)), 1)
        n.inputs["Emission Strength"].default_value = 0.55
        dome = [(math.sin(a) * r * 0.9 / G.PPU, math.cos(a) * r) for a in [i * math.pi / 2 / 18 for i in range(18)]]
        disc("Beacon dome", bx, by, top + 0.12, dome + [(r * 0.9 / G.PPU, 0.5)], amber)
        # the cone: frame, rubber surround, paper funnel going in, dust cap coming out
        cx, cy = G.CONE_C
        R = G.CONE_R
        paper = grain(material("Cone paper", srgb((40, 40, 38)), 0.0, 0.66, 0.0, 0.25), 90.0, 0.06)
        rubber = material("Surround", srgb((18, 19, 19)), 0.0, 0.40, 0.0, 0.35)
        disc("Cone frame", cx, cy, top, [(0, R + 6), (0.05, R + 4), (0.051, R - 6)], iron)
        disc("Cone hole", cx, cy, top + 0.004, [(0, R - 8), (0.004, 1)], slot)
        torus("Cone rim", cx, cy, top + 0.05, R + 1, 0.045, chrome)
        torus("Cone surround", cx, cy, top + 0.02, R - 16, 0.10, rubber)
        # a shallow funnel (seen from above: its walls fall away to the middle)
        disc("Cone paper", cx, cy, top - 0.0, [(0.07, R - 24), (0.045, R * 0.55), (0.02, R * 0.34), (0.015, 1)], paper)
        cap = material("Dust cap", srgb((58, 58, 56)), 0.0, 0.34, 0.2)
        cr = R * 0.34
        disc("Dust cap", cx, cy, top + 0.015, [(math.sin(a) * cr * 0.5 / G.PPU, math.cos(a) * cr) for a in [i * math.pi / 2 / 14 for i in range(14)]] + [(cr * 0.5 / G.PPU, 0.5)], cap)
        for k in range(8):
            a = math.tau * (k + 0.5) / 8
            px, py = cx + (R - 1) * math.cos(a), cy + (R - 1) * math.sin(a)
            disc("Cone bolt", px, py, top + 0.06, [(0, 5), (0.025, 4), (0.035, 2), (0.036, 0.3)], steel, 24)
        # the horn: a chrome-edged mouth with a throat
        hx, hy = G.HORN_C
        hr = G.HORN_R
        horn_m = material("Horn", (0.20, 0.21, 0.22), 1.0, 0.36)
        disc("Horn flange", hx, hy, top, [(0, hr + 6), (0.06, hr + 3), (0.061, hr - 4)], iron)
        disc("Horn throat", hx, hy, top + 0.004, [(0, hr - 4), (0.004, 1)], slot)
        for k, (rr, z) in enumerate(((hr - 4, 0.09), (hr * 0.66, 0.06), (hr * 0.40, 0.035))):
            torus("Horn ring %d" % k, hx, hy, top + z * 0.6, rr, 0.035, horn_m)
        disc("Horn plug", hx, hy, top + 0.01, [(0, 11), (0.05, 8), (0.07, 4), (0.071, 0.3)], horn_m)

    def the_pad():
        x, y, w, h = G.PAD
        b = 8
        for a in ((x - b, y - b, x + w + b, y), (x - b, y + h, x + w + b, y + h + b), (x - b, y - b, x, y + h + b), (x + w, y - b, x + w + b, y + h + b)):
            slab("Pad frame", *a, Z + 0.09, 0.12, chrome, 0.025, 4)

    def the_buttons():
        for b in G.BUTTONS:
            cx, cy = b["c"]
            r = G.BUTTON_R
            col = srgb(b["colour"])
            m = material("Cap " + b["name"], col, 0.0, 0.18, 0.6)
            n = m.node_tree.nodes["Principled BSDF"]
            if lit:
                n.inputs["Emission Color"].default_value = (*col, 1)
                n.inputs["Emission Strength"].default_value = 0.75 if b["name"] not in ("CUT", "KICK") else 0.42
            else:
                n.inputs["Base Color"].default_value = (*[v * 0.55 for v in col], 1)
            disc("Bezel " + b["name"], cx, cy, Z, [(0, r + 8), (0.08, r + 7), (0.11, r + 2), (0.111, r - 2)], bezel)
            torus("Ring " + b["name"], cx, cy, Z + 0.11, r + 2, 0.028, chrome)
            h = 0.06 if lit else 0.14
            disc("Cap " + b["name"], cx, cy, Z + 0.10, [(0, r - 2), (h * 0.7, r - 2), (h * 0.95, r - 6), (h * 1.08, r - 14), (h * 1.14, 0.5)], m)

    slab("Chassis", -120, -120, G.W + 120, G.H + 160, 0.10, 0.4, base, 0)
    panel_m = grain(
        projected(material("Enamel panel", PANEL, 0.0, 0.52, 0.0, 0.22),
                  G.plate(page_name, "print"), 0, 0, G.W, G.H, Z, top_only=PANEL),
        420.0, 0.015,
    )
    slab("Panel", G.CHEEK - 2, -60, G.W - G.CHEEK + 2, G.H + 90, Z, 0.30, panel_m, 0.02, 3)
    wood = birch()
    slab("Cheek L", -80, -90, G.CHEEK, G.H + 140, Z + 0.30, 0.9, wood, 0.04, 6)
    slab("Cheek R", G.W - G.CHEEK, -90, G.W + 80, G.H + 140, Z + 0.30, 0.9, wood, 0.04, 6)
    zc = Z + 0.29
    for px, py, sx, sy in ((0, 2, 1, 1), (G.CHEEK, 2, -1, 1), (0, G.H - 2, 1, -1), (G.CHEEK, G.H - 2, -1, -1),
                           (G.W, 2, -1, 1), (G.W - G.CHEEK, 2, 1, 1), (G.W, G.H - 2, -1, -1), (G.W - G.CHEEK, G.H - 2, 1, -1)):
        slab("Cheek corner a", min(px, px + sx * G.CHEEK), min(py, py + sy * 22), max(px, px + sx * G.CHEEK), max(py, py + sy * 22), zc + 0.05, 0.08, iron, 0.02, 4)
        slab("Cheek corner b", min(px, px + sx * 13), min(py, py + sy * 52), max(px, px + sx * 13), max(py, py + sy * 52), zc + 0.05, 0.08, iron, 0.02, 4)
    for px, py in ((18, 11), (G.W - 18, 11), (18, G.H - 11), (G.W - 18, G.H - 11)):
        screw(px, py, 0.075) if False else lathe(scene, "Rivet", wx(px), wy(py, zc + 0.05), zc + 0.05, [(0, 0.06, 0), (0.025, 0.05, 0), (0.04, 0.02, 0), (0.041, 0.005, 0)], steel, seg=32)
    for _, cell, _ in G.cells(page_name):
        p = G.parts(cell)
        knob(*p["knob"])
        window(p["window"])
    if page_name == "PLAY":
        the_stack()
        the_pad()
        the_buttons()

    def area(name, loc, power, color, size, height, aim=(0, 0, 0.3)):
        bpy.ops.object.light_add(type="AREA", location=loc)
        o = bpy.context.object
        o.name = name
        o.rotation_euler = (Vector(aim) - o.location).to_track_quat("-Z", "Y").to_euler()
        o.data.energy, o.data.color = power, color
        o.data.shape = "RECTANGLE"
        o.data.size, o.data.size_y = size, height

    area("Key softbox", (-8, 6, 15), 900, (1.0, 0.95, 0.88), 9, 6)
    area("Front fill", (2, -12, 9), 320, (1.0, 0.98, 0.95), 14, 4)
    area("Right edge", (12, 2, 7), 260, (0.90, 0.95, 1.0), 4, 8)
    area("Back strip", (0, 10, 7), 220, (1.0, 0.94, 0.86), 13, 1.2)

    bpy.ops.object.camera_add(location=(0, -ST * 40, CT * 40), rotation=(T, 0, 0))
    cam = bpy.context.object
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = G.W / G.PPU
    cam.data.clip_end = 500
    scene.camera = cam

    (OUT / "pointer.json").write_text(json.dumps(dict(
        dy=round(-KH * 1.008 * ST * G.PPU, 2),
        rx=round(R * G.CAP * G.PPU, 2),
        ry=round(R * G.CAP * CT * G.PPU, 2),
    ), indent=1) + "\n")
    scene.render.filepath = str(target or OUT / G.plate(page_name, "draft" if DRAFT else "plate"))
    bpy.ops.render.render(write_still=True)


for pname in PAGES_TO_RENDER:
    print("Rendering 3D plate:", pname, flush=True)
    render_page(pname)
    if pname == "PLAY":
        render_page(pname, True, OUT / ("draft_play_lit.png" if DRAFT else "plate_play_lit.png"))

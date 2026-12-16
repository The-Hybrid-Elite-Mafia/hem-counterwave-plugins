#!/usr/bin/env python3
"""HEM Elite Rack - photoreal control parts rendered in Blender (Cycles, path traced, denoised).

Run with the Blender Python module (pip install bpy):  python render_parts.py <outdir> [part ...]

Every part is modelled, lit by the same studio (one key softbox top-left, fill strips, dark room) and rendered top-down
with an orthographic camera so it drops straight onto the plate. Rotating controls are rendered as 128-frame filmstrips
(the whole knob turned, so highlights and shadows stay physically right), laid out in a grid of 16 columns.
Look follows Steve's HEM Elite Rack component library: dark machined gunmetal, chrome bezels, cyan/amber glow.
"""
import math, os, sys
import bpy, bmesh
from mathutils import Vector

OUT = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "ui")
ONLY = set(sys.argv[2:])
os.makedirs(OUT, exist_ok=True)
FRAMES, COLS = int(os.environ.get("HEM_FRAMES", "128")), 16
CYAN = (0.0, 0.871, 1.0)    # #00F0FF in linear light
AMBER = (1.0, 0.262, 0.0)   # #FF8C00 in linear light
SAMPLES = int(os.environ.get("HEM_SAMPLES", "48"))


# ------------------------------------------------------------------------------------------------ scene
def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = SAMPLES
    sc.cycles.use_denoising = True
    sc.cycles.max_bounces = 6
    sc.render.film_transparent = True
    sc.render.image_settings.file_format = "PNG"
    sc.render.image_settings.color_mode = "RGBA"
    sc.render.image_settings.color_depth = "8"
    sc.view_settings.view_transform = "Standard"   # keeps the neon saturated (AgX/Filmic bleach bright glow to white)
    world = bpy.data.worlds.new("w")
    sc.world = world
    world.use_nodes = True
    # studio room for the chrome to reflect: dark floor, a bright soft band around the walls (makes the bevel ring
    # highlights), brighter toward the key side, a dim ceiling so flat faces stay dark
    nt = world.node_tree
    bg = nt.nodes["Background"]
    tc = nt.nodes.new("ShaderNodeTexCoord")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(tc.outputs["Generated"], sep.inputs[0])
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    cr = ramp.color_ramp
    cr.elements[0].position, cr.elements[0].color = 0.0, (0.004, 0.004, 0.005, 1)
    cr.elements[1].position, cr.elements[1].color = 1.0, (0.05, 0.05, 0.055, 1)
    for pos, v in ((0.45, 0.004), (0.55, 0.55), (0.72, 0.9), (0.80, 0.12)):
        e = cr.elements.new(pos)
        e.color = (v, v, v * 1.04, 1)
    # Generated z of the world runs -1..1 -> map to 0..1
    mz = nt.nodes.new("ShaderNodeMath")
    mz.operation = "MULTIPLY_ADD"
    mz.inputs[1].default_value = 0.5
    mz.inputs[2].default_value = 0.5
    nt.links.new(sep.outputs["Z"], mz.inputs[0])
    nt.links.new(mz.outputs[0], ramp.inputs["Fac"])
    side = nt.nodes.new("ShaderNodeMath")     # brighter toward -x (the key side)
    side.operation = "MULTIPLY_ADD"
    side.inputs[1].default_value = -0.35
    side.inputs[2].default_value = 1.0
    nt.links.new(sep.outputs["X"], side.inputs[0])
    mul = nt.nodes.new("ShaderNodeMixRGB")
    mul.blend_type = "MULTIPLY"
    mul.inputs[0].default_value = 1.0
    nt.links.new(ramp.outputs["Color"], mul.inputs[1])
    nt.links.new(side.outputs[0], mul.inputs[2])
    nt.links.new(mul.outputs[0], bg.inputs[0])
    bg.inputs[1].default_value = 1.0
    # studio: big soft key top-left, a cool rim strip right, a warm low strip, a ceiling panel for chrome reflections
    def area(name, loc, rot, size, energy, color=(1, 1, 1), shape="RECTANGLE", sy=None):
        l = bpy.data.lights.new(name, "AREA")
        l.shape = shape
        l.size = size
        if sy is not None:
            l.size_y = sy
        l.energy = energy
        l.color = color
        o = bpy.data.objects.new(name, l)
        o.location = loc
        o.rotation_euler = rot
        sc.collection.objects.link(o)
    area("key", (-4, 4, 6), (math.radians(-35), math.radians(-30), 0), 5.0, 420)
    area("rim", (6, -1, 3), (math.radians(10), math.radians(62), 0), 6.0, 160, (0.85, 0.93, 1.0), "RECTANGLE", 0.6)
    # soft overhead fill: a big disc above the camera, so flat faces see no light edge in their reflection
    area("top", (0, 0, 30), (0, 0, 0), 40.0, 250, (1, 1, 1), "DISK")
    return sc


def camera(sc, w, h, px_w, px_h):
    cam = bpy.data.cameras.new("cam")
    cam.type = "ORTHO"
    cam.ortho_scale = max(w, h)
    o = bpy.data.objects.new("cam", cam)
    o.location = (0, 0, 20)
    sc.collection.objects.link(o)
    sc.camera = o
    sc.render.resolution_x, sc.render.resolution_y = px_w, px_h
    sc.render.resolution_percentage = 100
    cam.sensor_fit = "HORIZONTAL" if w >= h else "VERTICAL"
    return o


def link(sc, me, name, mat=None, loc=(0, 0, 0)):
    o = bpy.data.objects.new(name, me)
    o.location = loc
    if mat:
        o.data.materials.append(mat)
    sc.collection.objects.link(o)
    return o


# ------------------------------------------------------------------------------------------------ materials
def principled(name, base, metallic=1.0, rough=0.3, aniso=0.0, radial=False, emit=None, emit_strength=0.0, coat=0.0,
               ior=1.45, transmission=0.0, bump=None):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    p = nt.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = (*base, 1)
    p.inputs["Metallic"].default_value = metallic
    p.inputs["Roughness"].default_value = rough
    p.inputs["IOR"].default_value = ior
    if transmission:
        p.inputs["Transmission Weight"].default_value = transmission
    if coat:
        p.inputs["Coat Weight"].default_value = coat
        p.inputs["Coat Roughness"].default_value = 0.05
    if aniso:
        p.inputs["Anisotropic"].default_value = aniso
        tg = nt.nodes.new("ShaderNodeTangent")
        tg.direction_type = "RADIAL"
        tg.axis = "Z"
        if radial:
            nt.links.new(tg.outputs[0], p.inputs["Tangent"])
    if emit is not None:
        p.inputs["Emission Color"].default_value = (*emit, 1)
        p.inputs["Emission Strength"].default_value = emit_strength
    if bump is not None:
        # fine machining grain: noise stretched along the brush direction
        tc = nt.nodes.new("ShaderNodeTexCoord")
        mp = nt.nodes.new("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = bump[0]
        nz = nt.nodes.new("ShaderNodeTexNoise")
        nz.inputs["Scale"].default_value = 60.0
        nz.inputs["Detail"].default_value = 8.0
        bp = nt.nodes.new("ShaderNodeBump")
        bp.inputs["Strength"].default_value = bump[1]
        bp.inputs["Distance"].default_value = 0.002
        nt.links.new(tc.outputs["Object"], mp.inputs["Vector"])
        nt.links.new(mp.outputs["Vector"], nz.inputs["Vector"])
        nt.links.new(nz.outputs["Fac"], bp.inputs["Height"])
        nt.links.new(bp.outputs["Normal"], p.inputs["Normal"])
    return m


def mats(glow):
    return {
        "gun": principled("gun", (0.20, 0.21, 0.23), 1.0, 0.32, bump=((1, 1, 1), 0.15)),
        "dark": principled("dark", (0.03, 0.032, 0.036), 0.9, 0.45),
        "chrome": principled("chrome", (0.62, 0.64, 0.68), 1.0, 0.10),
        "satin": principled("satin", (0.55, 0.57, 0.60), 1.0, 0.22, aniso=0.85, radial=True),
        "cap": principled("cap", (0.09, 0.095, 0.105), 1.0, 0.24, aniso=0.9, radial=True),
        "glow": principled("glow", (0.02, 0.02, 0.02), 0.0, 0.3, emit=glow, emit_strength=1.0),
        "glowsoft": principled("glowsoft", glow, 0.0, 0.25, emit=glow, emit_strength=0.9),
        "lens": principled("lens", (0.02, 0.02, 0.025), 0.0, 0.04, coat=1.0, ior=1.5),
        "rubber": principled("rubber", (0.02, 0.02, 0.022), 0.0, 0.65),
    }


# ------------------------------------------------------------------------------------------------ meshes
def lathe(name, profile, seg=192, ridges=0, ridge_depth=0.0, ridge_rows=None):
    """Solid of revolution from (r, z) points; optional knurl: radius modulated by a square-ish wave on rows whose
    index is in ridge_rows."""
    bm = bmesh.new()
    rings = []
    for i, (r, z) in enumerate(profile):
        ring = []
        for k in range(seg):
            a = 2 * math.pi * k / seg
            rr = r
            if ridges and ridge_rows and i in ridge_rows:
                s = math.cos(a * ridges)
                rr = r - ridge_depth * (0.5 - 0.5 * math.copysign(min(1.0, abs(s) * 3.0), s))
            ring.append(bm.verts.new((rr * math.cos(a), rr * math.sin(a), z)))
        rings.append(ring)
    for i in range(len(rings) - 1):
        for k in range(seg):
            k2 = (k + 1) % seg
            bm.faces.new((rings[i][k], rings[i][k2], rings[i + 1][k2], rings[i + 1][k]))
    # close the top
    top = bm.verts.new((0, 0, profile[-1][1]))
    for k in range(seg):
        bm.faces.new((rings[-1][k], rings[-1][(k + 1) % seg], top))
    me = bpy.data.meshes.new(name)
    bm.normal_update()
    bm.to_mesh(me)
    bm.free()
    for p in me.polygons:
        p.use_smooth = True
    return me


def box(name, sx, sy, sz, bevel=0.0, seg=4):
    bpy.ops.mesh.primitive_cube_add(size=1)
    o = bpy.context.active_object
    o.name = name
    o.scale = (sx, sy, sz)
    bpy.ops.object.transform_apply(scale=True)
    if bevel > 0:
        md = o.modifiers.new("b", "BEVEL")
        md.width = bevel
        md.segments = seg
        md.limit_method = "NONE"
    bpy.ops.object.shade_smooth()
    return o


def disc(name, r, z0, z1, seg=128):
    bpy.ops.mesh.primitive_cylinder_add(vertices=seg, radius=r, depth=z1 - z0, location=(0, 0, (z0 + z1) / 2))
    o = bpy.context.active_object
    o.name = name
    return o


def ring_dashes(sc, parent, r0, r1, z, n, fill, mat):
    """n short glowing dashes on a ring (the lit scale ring of the library knob)."""
    for i in range(n):
        a = 2 * math.pi * i / n
        w = 2 * math.pi * r1 / n * fill
        o = box("dash%d" % i, r1 - r0, w, 0.01, 0.0)
        o.location = ((r0 + r1) / 2 * math.cos(a), (r0 + r1) / 2 * math.sin(a), z)
        o.rotation_euler = (0, 0, a)
        o.data.materials.append(mat)
        o.parent = parent


# ------------------------------------------------------------------------------------------------ render helpers
def render_to(path):
    bpy.context.scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


def grid(paths, out, cols=COLS):
    """Filmstrip grid, `cols` frames a row."""
    import numpy as np, cv2
    ims = [cv2.imread(p, cv2.IMREAD_UNCHANGED) for p in paths]
    h, w = ims[0].shape[:2]
    rows = (len(ims) + cols - 1) // cols
    g = np.zeros((rows * h, cols * w, 4), np.uint8)
    for i, im in enumerate(ims):
        g[(i // cols) * h:(i // cols + 1) * h, (i % cols) * w:(i % cols + 1) * w] = im
    cv2.imwrite(out, g, [cv2.IMWRITE_PNG_COMPRESSION, 9])
    for p in paths:
        os.remove(p)


# ------------------------------------------------------------------------------------------------ parts
SWEEP = 135.0  # knob sweep each side of 12 o'clock, same as the plugin framework


def knob(name, glow, px=384):
    """Machined knob: knurled gunmetal skirt, chrome bevel ring, concentric-brushed dark cap with a lit pointer
    groove. 128 frames from -135 to +135 degrees."""
    sc = reset()
    M = mats(glow)
    camera(sc, 2.5, 2.5, px, px)
    pivot = bpy.data.objects.new("pivot", None)
    sc.collection.objects.link(pivot)
    # plate under it only for the contact shadow: shadow catcher
    pl = link(sc, lathe("pl", [(3.0, -0.002), (3.0, 0.0)], 64), "plate", M["dark"])
    pl.is_shadow_catcher = True
    skirt = link(sc, lathe("skirt", [(1.0, 0.0), (1.0, 0.02), (0.995, 0.05), (0.995, 0.30), (0.98, 0.33), (0.94, 0.34)], 360,
                           ridges=90, ridge_depth=0.025, ridge_rows={2, 3}), "skirt", M["gun"])
    bezel = link(sc, lathe("bezel", [(0.94, 0.34), (0.92, 0.37), (0.86, 0.385), (0.80, 0.38)], 256), "bezel", M["chrome"])
    groove = link(sc, lathe("groove", [(0.80, 0.38), (0.80, 0.36), (0.74, 0.36), (0.74, 0.40)], 256), "groove", M["dark"])
    cap = link(sc, lathe("cap", [(0.74, 0.40), (0.73, 0.43), (0.70, 0.445), (0.5, 0.455), (0.2, 0.46), (0.0, 0.461)], 256),
               "cap", M["cap"])
    for o in (skirt, bezel, groove, cap):
        o.parent = pivot
    # pointer: a lit groove from near the centre to the cap's edge, at 12 o'clock (+y)
    ptr = box("ptr", 0.05, 0.50, 0.02, 0.01)
    ptr.location = (0, 0.42, 0.455)
    ptr.data.materials.append(M["glow"])
    ptr.parent = pivot
    # The knob is a solid of revolution: turning it changes nothing but the pointer (the 90 knurl ridges are below a
    # pixel at plugin sizes). So the body is rendered once, still, and the 128-frame filmstrip carries only the pointer:
    # the body turns into a holdout (cut out of the picture, but still hiding what is behind it) while the pointer is
    # rendered at each angle, lit by the same studio. Same picture as a full-knob strip, a tenth of the file size.
    ptr.hide_render = True
    render_to(os.path.join(OUT, name + "_body.png"))
    ptr.hide_render = False
    hold = bpy.data.materials.new("hold")
    hold.use_nodes = True
    nt = hold.node_tree
    nt.nodes.remove(nt.nodes["Principled BSDF"])
    ho = nt.nodes.new("ShaderNodeHoldout")
    nt.links.new(ho.outputs[0], nt.nodes["Material Output"].inputs["Surface"])
    for o in (skirt, bezel, groove, cap, pl):
        o.data.materials.clear()
        o.data.materials.append(hold)
    pl.is_shadow_catcher = False
    paths = []
    for i in range(FRAMES):
        deg = -SWEEP + 2 * SWEEP * i / max(1, FRAMES - 1)
        pivot.rotation_euler = (0, 0, -math.radians(deg))   # clockwise seen from above
        p = os.path.join(OUT, "_%s_%03d.png" % (name, i))
        render_to(p)
        paths.append(p)
    grid(paths, os.path.join(OUT, name + "_ptr.png"))


def fader_cap(name, glow, px_w=180, vertical=True):
    """Fader cap: brushed aluminium block with chamfered edges, finger dish and a lit centre line."""
    sc = reset()
    M = mats(glow)
    w, l = (0.9, 1.0) if vertical else (1.0, 0.9)
    camera(sc, 1.3, 1.3, px_w, px_w)
    pl = link(sc, lathe("pl", [(3.0, -0.002), (3.0, 0.0)], 64), "plate", M["dark"])
    pl.is_shadow_catcher = True
    b = box("cap", w, l, 0.35, 0.08, 5)
    b.location = (0, 0, 0.175)
    b.data.materials.append(principled("alu", (0.62, 0.64, 0.67), 1.0, 0.24, bump=((40, 1, 1) if vertical else (1, 40, 1), 0.25)))
    line = box("line", w * 1.0 if vertical else 0.05, 0.05 if vertical else l * 1.0, 0.02, 0.005)
    line.location = (0, 0, 0.352)
    line.data.materials.append(M["glow"])
    for s in (-1, 1):  # grip grooves
        g = box("g", w * 0.92 if vertical else 0.02, 0.02 if vertical else l * 0.92, 0.02, 0.0)
        g.location = (0, s * 0.22, 0.35) if vertical else (s * 0.22, 0, 0.35)
        g.data.materials.append(M["dark"])
    render_to(os.path.join(OUT, name + ".png"))


def button(name, glow, lit, px=256):
    """Square push button: chrome chamfered bezel, recessed face (lit: glowing frosted face)."""
    sc = reset()
    M = mats(glow)
    camera(sc, 1.25, 1.25, px, px)
    pl = link(sc, lathe("pl", [(3.0, -0.002), (3.0, 0.0)], 64), "plate", M["dark"])
    pl.is_shadow_catcher = True
    bz = box("bezel", 1.1, 1.1, 0.16, 0.10, 3)
    bz.location = (0, 0, 0.08)
    bz.data.materials.append(M["chrome"])
    inner = box("well", 0.86, 0.86, 0.12, 0.03, 2)
    inner.location = (0, 0, 0.11)
    inner.data.materials.append(M["dark"])
    face = box("face", 0.80, 0.80, 0.10, 0.05, 4)
    face.location = (0, 0, 0.13)
    face.data.materials.append(principled("face", tuple(c * 0.35 for c in glow), 0.0, 0.32, emit=glow, emit_strength=0.55, coat=0.6)
                               if lit else principled("face", (0.07, 0.075, 0.08), 0.6, 0.38, coat=0.4))
    render_to(os.path.join(OUT, name + ".png"))


def led(name, glow, lit, px=128):
    """Round LED: chrome bezel ring, domed lens (lit: glowing)."""
    sc = reset()
    M = mats(glow)
    camera(sc, 1.3, 1.3, px, px)
    pl = link(sc, lathe("pl", [(3.0, -0.002), (3.0, 0.0)], 64), "plate", M["dark"])
    pl.is_shadow_catcher = True
    link(sc, lathe("bz", [(0.55, 0.0), (0.55, 0.06), (0.52, 0.12), (0.44, 0.13), (0.40, 0.10)], 128), "bz", M["chrome"])
    lens = principled("lens", glow if lit else tuple(c * 0.25 for c in glow), 0.0, 0.06, coat=1.0, ior=1.5,
                      emit=glow, emit_strength=1.0 if lit else 0.0)
    link(sc, lathe("ln", [(0.40, 0.10), (0.38, 0.14), (0.30, 0.18), (0.15, 0.20), (0.0, 0.205)], 128), "ln", lens)
    render_to(os.path.join(OUT, name + ".png"))


def power(name, glow, lit, px=256):
    """Round power button: chrome ring, dark domed cap with the power symbol lit or dark."""
    sc = reset()
    M = mats(glow)
    camera(sc, 1.25, 1.25, px, px)
    pl = link(sc, lathe("pl", [(3.0, -0.002), (3.0, 0.0)], 64), "plate", M["dark"])
    pl.is_shadow_catcher = True
    link(sc, lathe("bz", [(0.56, 0.0), (0.56, 0.08), (0.53, 0.15), (0.47, 0.16), (0.45, 0.12)], 192), "bz", M["chrome"])
    link(sc, lathe("cp", [(0.45, 0.12), (0.44, 0.16), (0.38, 0.19), (0.2, 0.205), (0.0, 0.21)], 192), "cp", M["cap"])
    sym = principled("sym", (0.5, 0.5, 0.5) if not lit else (0.05, 0.05, 0.05), 0.3 if not lit else 0.0, 0.3,
                     emit=glow, emit_strength=1.0 if lit else 0.0)
    # power symbol: open ring (arc 300 deg) + bar
    bpy.ops.mesh.primitive_torus_add(major_radius=0.2, minor_radius=0.022, major_segments=96, minor_segments=12, location=(0, 0, 0.215))
    t = bpy.context.active_object
    bm = bmesh.new()
    bm.from_mesh(t.data)
    gone = [v for v in bm.verts if v.co.y > 0 and abs(math.atan2(v.co.x, v.co.y)) < math.radians(32)]
    bmesh.ops.delete(bm, geom=gone, context="VERTS")
    bm.to_mesh(t.data)
    bm.free()
    t.data.materials.append(sym)
    bar = box("bar", 0.045, 0.22, 0.04, 0.02)
    bar.location = (0, 0.12, 0.215)
    bar.data.materials.append(sym)
    render_to(os.path.join(OUT, name + ".png"))


def screw(sc, M, x, y, z, r=0.07):
    link(sc, lathe("sc", [(r, z), (r * 0.95, z + 0.02), (r * 0.7, z + 0.035), (0.0, z + 0.04)], 48), "screw", M["chrome"], (x, y, 0))
    slot = box("slot", r * 1.6, r * 0.25, 0.02, 0.0)
    slot.location = (x, y, z + 0.035)
    slot.rotation_euler = (0, 0, math.radians(35))
    slot.data.materials.append(M["dark"])


def fader_track(name, glow, vertical, scale=2):
    """Fader track plate. Units = the 1x pixel geometry the plugin's Fader view uses (track 149x557 vertical,
    704x106 horizontal; cap rests 76.5 / 85 px from the low end and tops out 92 / 74 px from the high end), /100.
    Slot + glowing channel between the two cap stops, 4 screws, chamfered gunmetal plate."""
    sc = reset()
    M = mats(glow)
    W, L = (1.49, 5.57) if vertical else (7.04, 1.06)
    camera(sc, W, L, int(round(W * 100 * scale)), int(round(L * 100 * scale)))
    b = box("plate", W, L, 0.16, 0.06, 3)
    b.location = (0, 0, -0.08)
    b.data.materials.append(principled("plt", (0.11, 0.12, 0.135), 1.0, 0.34,
                                       bump=(((1, 30, 1) if vertical else (30, 1, 1)), 0.2)))
    # recessed bed + slot
    if vertical:
        lo, hi = -L / 2 + 0.765, L / 2 - 0.92
        bed = box("bed", 0.56, hi - lo + 0.55, 0.04, 0.03, 2)
        bed.location = (0, (lo + hi) / 2, 0.0)
        sl = box("slot", 0.09, hi - lo + 0.30, 0.02, 0.008, 2)
        sl.location = (0, (lo + hi) / 2, 0.016)
        gl = box("glow", 0.034, hi - lo + 0.26, 0.01, 0.004)
        gl.location = (0, (lo + hi) / 2, 0.028)
    else:
        lo, hi = -W / 2 + 0.85, W / 2 - 0.74
        bed = box("bed", hi - lo + 0.55, 0.56, 0.04, 0.03, 2)
        bed.location = ((lo + hi) / 2, 0, 0.0)
        sl = box("slot", hi - lo + 0.30, 0.09, 0.02, 0.008, 2)
        sl.location = ((lo + hi) / 2, 0, 0.016)
        gl = box("glow", hi - lo + 0.26, 0.034, 0.01, 0.004)
        gl.location = ((lo + hi) / 2, 0, 0.028)
    bed.data.materials.append(M["dark"])
    sl.data.materials.append(principled("void", (0.0, 0.0, 0.0), 0.0, 0.9))
    gl.data.materials.append(M["glowsoft"])
    # no tick marks on the plate itself: every plugin prints its own true scale beside the fader, and art ticks
    # would not line up with it
    for i in range(0):
        t = lo + (hi - lo) * i / 10
        for s_ in (-1, 1):
            tk = box("tk", 0.10 if vertical else 0.018, 0.018 if vertical else 0.10, 0.01, 0.0)
            tk.location = (s_ * 0.40, t, 0.005) if vertical else (t, s_ * 0.40, 0.005)
            tk.data.materials.append(M["glowsoft"])
    ix, iy = W / 2 - 0.13, L / 2 - 0.13
    for x in (-ix, ix):
        for y in (-iy, iy):
            screw(sc, M, x, y, 0.0)
    render_to(os.path.join(OUT, name + ".png"))


def vu(name, scale=2):
    """Analog meter housing: chamfered chrome bezel with screws, smoked glass over a warm backlit face. Units = the
    1x pixel geometry the NeedleMeter view uses (370x222, face 28,50 - 342,190), /100. The plugin draws the true
    scale and the live needle on the face."""
    sc = reset()
    M = mats(AMBER)
    W, H = 3.70, 2.22
    camera(sc, W, H, int(W * 100 * scale), int(H * 100 * scale))
    fr = box("frame", W, H, 0.20, 0.10, 4)
    fr.location = (0, 0, -0.10)
    fr.data.materials.append(principled("frm", (0.20, 0.21, 0.23), 1.0, 0.25, bump=((30, 1, 1), 0.15)))
    fx0, fy0, fx1, fy1 = 0.28, 0.50, 3.42, 1.90
    cx, cy = (fx0 + fx1) / 2 - W / 2, H / 2 - (fy0 + fy1) / 2
    fw, fh = fx1 - fx0, fy1 - fy0
    lip = box("lip", fw + 0.12, fh + 0.12, 0.06, 0.04, 3)
    lip.location = (cx, cy, 0.02)
    lip.data.materials.append(M["chrome"])
    face = box("face", fw, fh, 0.02, 0.0)
    face.location = (cx, cy, 0.04)
    fm = principled("vuface", (0.95, 0.78, 0.48), 0.0, 0.8, emit=(1.0, 0.62, 0.25), emit_strength=0.55, coat=0.35)
    # backlight falls off toward the face edges (bulbs behind the middle of the face)
    nt = fm.node_tree
    tc = nt.nodes.new("ShaderNodeTexCoord")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (2.0 / fw, 2.0 / fh * 0.8, 1.0)
    gr = nt.nodes.new("ShaderNodeTexGradient")
    gr.gradient_type = "QUADRATIC_SPHERE"
    mr = nt.nodes.new("ShaderNodeMapRange")
    mr.inputs["To Min"].default_value = 0.22
    mr.inputs["To Max"].default_value = 0.85
    nt.links.new(tc.outputs["Object"], mp.inputs["Vector"])
    nt.links.new(mp.outputs["Vector"], gr.inputs["Vector"])
    nt.links.new(gr.outputs["Fac"], mr.inputs["Value"])
    nt.links.new(mr.outputs["Result"], nt.nodes["Principled BSDF"].inputs["Emission Strength"])
    face.data.materials.append(fm)
    for x in (-W / 2 + 0.16, W / 2 - 0.16):
        for y in (-H / 2 + 0.16, H / 2 - 0.16):
            screw(sc, M, x, y, 0.0, 0.08)
    # amber accent light bars top and bottom (the library meters' lit trim)
    for y in (H / 2 - 0.20, -H / 2 + 0.20):
        bar = box("bar", 1.4, 0.035, 0.01, 0.0)
        bar.location = (0, y, 0.005)
        bar.data.materials.append(M["glow"])
    render_to(os.path.join(OUT, name + ".png"))


JOBS = {
    "vu3d": lambda: vu("vu3d"),
    "track3d_v_cyan": lambda: fader_track("track3d_v_cyan", CYAN, True),
    "track3d_v_amber": lambda: fader_track("track3d_v_amber", AMBER, True),
    "track3d_h_cyan": lambda: fader_track("track3d_h_cyan", CYAN, False),
    "track3d_h_amber": lambda: fader_track("track3d_h_amber", AMBER, False),
    "fadercap_v_cyan": lambda: fader_cap("fadercap_v_cyan", CYAN, vertical=True),
    "fadercap_v_amber": lambda: fader_cap("fadercap_v_amber", AMBER, vertical=True),
    "fadercap_h_cyan": lambda: fader_cap("fadercap_h_cyan", CYAN, vertical=False),
    "fadercap_h_amber": lambda: fader_cap("fadercap_h_amber", AMBER, vertical=False),
    "btn3d_cyan": lambda: button("btn3d_cyan", CYAN, True),
    "btn3d_amber": lambda: button("btn3d_amber", AMBER, True),
    "btn3d_off": lambda: button("btn3d_off", CYAN, False),
    "power3d_cyan": lambda: power("power3d_cyan", CYAN, True),
    "power3d_amber": lambda: power("power3d_amber", AMBER, True),
    "power3d_off": lambda: power("power3d_off", CYAN, False),
}
for c, g in {"cyan": CYAN, "amber": AMBER, "green": (0.05, 1.0, 0.12), "red": (1.0, 0.02, 0.01)}.items():
    JOBS["led3d_" + c] = (lambda c=c, g=g: led("led3d_" + c, g, True))
    JOBS["led3d_" + c + "_off"] = (lambda c=c, g=g: led("led3d_" + c + "_off", g, False))

JOBS["knob_cyan"] = lambda: knob("knob_cyan", CYAN)
JOBS["knob_amber"] = lambda: knob("knob_amber", AMBER)

if __name__ == "__main__":
    for k, fn in JOBS.items():
        if not ONLY or k in ONLY:
            print("render", k, flush=True)
            fn()

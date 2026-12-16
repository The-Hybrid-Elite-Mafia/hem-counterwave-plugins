#!/usr/bin/env python3
# HEM DepthMatrix - builds the editor resources from Steve's faceplate mockup.
# Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#
#   python3 tools/make_depthmatrix_assets.py [--preview out.png]
# Needs: Pillow, numpy, opencv-python-headless (build time only, never shipped).
# Input : art/mixing/depthmatrix_mockup.png (1672 x 941, the AI mockup with every control painted in)
# Output: plugins/depthmatrix/resource/*.png and plugins/depthmatrix/source/DepthMatrixLayout.h
#
# What happens to the mockup (Steve: "remove the knobs, sliders, meters, cut them out, drop them back in"):
#   - all 52 knobs: the painted caps, value arcs, pointers and dot scales are removed; each knob is put back as a chrome
#     cap sitting in a black well with a fresh dot scale. The cap stays still (its light does not turn, like a real
#     knob); the editor draws the live pointer and the glowing value arc in the well at the real value
#   - every painted value (readout boxes, preset name, the DUAL ECHO title, the SYNC note value) is cleared; the editor
#     prints the real values
#   - the eight channel faders (caps, glowing fills) are removed and the slots rebuilt empty; the cap is cut out once
#     and drawn live; the fader scale is reprinted correctly (the mockup printed +12 +6 0 -6 -12 -24 -24 -48, with a
#     "-28" on one strip): +12 +6 0 -6 -12 -24 -36 -48
#   - the INPUT / OUTPUT LED bars are emptied; the editor lights them from the real levels
#   - every tab and switch is rebuilt unlit in the plate; lit / unlit sprites with rendered labels are made here
#   - MASTER BYPASS: lit sprite cut from the mockup, dark sprite made from it; LOCK MIX: open / closed padlock sprites
#   - art fix: the reverb editor's last knob was painted "HUGE DECAY" on every reverb: it becomes SIZE (room size)
import os
import sys

import cv2
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hem_art as A  # noqa: E402
import make_graphicforge_assets as G  # noqa: E402  (shared cutting helpers)

SRC = os.path.join(A.ROOT, "art", "mixing", "depthmatrix_mockup.png")
OUT = os.path.join(A.ROOT, "plugins", "depthmatrix", "resource")
LAYOUT = os.path.join(A.ROOT, "plugins", "depthmatrix", "source", "DepthMatrixLayout.h")
S = 0.75  # editor = mockup x 0.75 (1254 x 706)

# ---- knobs: (name, centre, cap radius, dot-scale radius), measured on the mockup (Hough circles + radial profiles)
CAP = {"time": (26.0, 34.5), "dly": (22.3, 29.5), "ens": (23.0, 29.2), "rev": (24.8, 31.5), "mx": (18.3, 23.6),
       "st": (22.0, 27.8), "io": (25.5, 32.0), "wd": (20.5, 26.0)}
KNOBS = [
    ("Time1", (249.6, 252.6), "time"), ("Time2", (408.1, 250.4), "time"),
    ("Feedback", (210.6, 373.6), "dly"), ("Offset", (323.6, 374.1), "dly"), ("ModDepth", (438.4, 373.1), "dly"),
    ("ModRate", (551.9, 374.9), "dly"), ("EnsWidth", (559.6, 484.6), "ens"),
    ("Predelay", (686.1, 458.1), "rev"), ("Rt", (778.6, 458.9), "rev"), ("RtLow", (868.1, 457.9), "rev"),
    ("RtHigh", (961.6, 458.9), "rev"), ("Size", (1051.9, 457.9), "rev"),
    ("Input", (1521.1, 638.6), "io"), ("Output", (1521.4, 770.6), "io"), ("Wet", (1520.6, 882.6), "wd"),
]
MATRIX_X = [1240.9, 1323.2, 1410.5, 1501.8, 1599.2]
MATRIX_Y = [238.6, 322.8, 407.5, 492.3]
for r, y in enumerate(MATRIX_Y):
    for c, x in enumerate(MATRIX_X):
        KNOBS.append(("Mx%d%d" % (r, c), (x, y), "mx"))
SLOT_X = [47.5, 226.5, 407.5, 588.0, 766.0, 943.0, 1122.0, 1301.0]  # fader slot centres
HP_C = [(135.6, 667.1), (316.4, 667.1), (497.1, 667.1), (678.1, 666.6), (853.9, 666.1), (1033.6, 666.9), (1213.4, 666.6), (1391.9, 667.4)]
LP_C = [(136.9, 778.6), (316.9, 779.4), (498.6, 777.1), (679.1, 779.1), (855.9, 777.1), (1035.1, 777.1), (1214.1, 778.9), (1393.6, 778.6)]
for s in range(8):
    KNOBS.append(("Hp%d" % s, HP_C[s], "st"))
    KNOBS.append(("Lp%d" % s, LP_C[s], "st"))

# ---- value readouts: the painted text's bounding box (the box borders stay on the plate)
READ = {
    "Time1": (224, 291, 276, 307), "Time2": (382, 291, 435, 307), "Feedback": (190, 407, 229, 429), "Offset": (306, 408, 342, 424),
    "ModDepth": (420, 408, 459, 424), "ModRate": (524, 408, 578, 424), "EnsWidth": (541, 517, 578, 533),
    "Predelay": (665, 502, 709, 518), "Rt": (759, 501, 796, 518), "RtLow": (849, 501, 885, 518), "RtHigh": (940, 502, 978, 518),
    "Size": (1035, 501, 1071, 518), "Input": (1495, 675, 1541, 691), "Output": (1495, 806, 1541, 822), "Wet": (1502, 910, 1539, 926),
    "Div": (528, 270, 556, 287), "Preset": (1205, 71, 1283, 89), "DelayTitle": (50, 203, 153, 221),
}
MX_READ_Y = [(267, 283), (351, 367), (436, 453), (520, 537)]
for r, (y0, y1) in enumerate(MX_READ_Y):
    for c, x in enumerate(MATRIX_X):
        READ["Mx%d%d" % (r, c)] = (int(x - 27), y0, int(x + 28), y1)
for s in range(8):
    READ["Hp%d" % s] = (int(HP_C[s][0] - 25), 702, int(HP_C[s][0] + 25), 719)
    READ["Lp%d" % s] = (int(LP_C[s][0] - 30), 815, int(LP_C[s][0] + 30), 832)
# readout boxes (for the editor's text: the box interior), measured around the text
BOX_PAD = {"Time1": (14, 6), "Time2": (14, 6)}

# ---- faders
SLOT_TOP, SLOT_BOTTOM = 619, 838
Y_MARK_TOP, Y_MARK_BOTTOM = 631, 806          # +12 and -48 rows (the editor's fader law puts the marks evenly between)
MARKS = ["+12", "+6", "0", "-6", "-12", "-24", "-36", "-48"]
CAP_RECT = (34, 644, 62, 681)                 # strip 1's painted fader cap

# ---- meters (INPUT, OUTPUT): two LED bars each
METERS = [((1583, 586, 1598, 692), (1605, 586, 1620, 692)), ((1583, 718, 1598, 822), (1605, 718, 1620, 822))]
METER_MARKS = [[(0, 595), (-6, 614), (-12, 635), (-24, 654), (-48, 672)], [(0, 726), (-6, 746), (-12, 767), (-24, 787), (-48, 806)]]

# ---- tabs and switches (body rects)
DELAY_TABS = [("DUAL ECHO", (46, 153, 178, 184)), ("TRIGGER ECHO", (181, 153, 312, 184)), ("SLAPBACK", (316, 153, 447, 184)),
              ("ENSEMBLE", (451, 153, 588, 184))]
REVERB_TABS = [("PLATE", (665, 153, 773, 184)), ("ROOM", (778, 153, 873, 184)), ("HALL", (878, 153, 978, 184)), ("HUGE", (983, 153, 1088, 184))]
BUTTONS = {  # name: (label, rect)
    "TrigOn": ("ON", (39, 494, 95, 531)), "TrigAuto": ("AUTO", (112, 494, 169, 531)), "TrigManual": ("MANUAL", (173, 494, 228, 531)),
    "Vso0": ("7.5 IPS", (257, 494, 313, 531)), "Vso1": ("15 IPS", (321, 494, 378, 531)), "Vso2": ("30 IPS", (386, 494, 442, 531)),
}
EN_X = [46.0, 224.5, 405.5, 585.5, 763.5, 940.0, 1118.5, 1299.5]
for s in range(8):
    for k, (lab, dx) in enumerate((("EN", 0), ("SOLO", 55), ("MUTE", 110))):
        cx = EN_X[s] + dx
        BUTTONS["%s%d" % (("En", "Solo", "Mute")[k], s)] = (lab, (int(cx - 22), 853, int(cx + 22), 893))
SYNC = (510, 224, 602, 260)
DROPDOWN = (508, 267, 602, 290)
MASTER = (1600, 122, 1637, 165)
LOCK = (1600, 861, 1645, 912)
HOTSPOTS = {"HotPrev": (1148, 62, 1171, 96), "HotNext": (1309, 62, 1332, 96), "PresetName": (1173, 62, 1307, 96),
            "HotSave": (1341, 62, 1381, 98), "HotAB": (1387, 62, 1426, 98), "HotUndo": (1432, 62, 1476, 98),
            "HotRedo": (1479, 62, 1521, 98), "HotHelp": (1524, 62, 1558, 98), "HotHelpText": (1505, 22, 1556, 46),
            "HotDiv": DROPDOWN}
AB_TEXT = (1393, 70, 1420, 90)


def disc_fill(arr, cx, cy, rad, rng):
    """Replaces a disc with the plate around it: per row, the colour runs from the plate just left of the disc to the
    plate just right of it (dark pixels only, so nearby labels do not bleed in), plus the plate's fine grain."""
    H, W = arr.shape[:2]
    y0, y1 = int(cy - rad - 1), int(cy + rad + 2)
    lum = arr.astype(np.float32).mean(axis=2)
    for y in range(max(0, y0), min(H, y1)):
        dy = y - cy
        if abs(dy) > rad:
            continue
        half = np.sqrt(max(0.0, rad * rad - dy * dy))
        xa, xb = int(np.floor(cx - half)), int(np.ceil(cx + half))
        def side(xs):
            xs = [x for x in xs if 0 <= x < W]
            px = arr[y, xs].astype(np.float32)
            lv = lum[y, xs]
            ok = lv < np.percentile(lv, 60) + 1
            return np.median(px[ok], axis=0)
        left = side(range(xa - 7, xa - 1))
        right = side(range(xb + 2, xb + 8))
        for x in range(xa, xb + 1):
            t = (x - xa) / max(1, xb - xa)
            arr[y, x] = np.clip(left * (1 - t) + right * t + rng.normal(0, 1.4), 0, 255)
    return arr


def smooth_disc(arr, cx, cy, rad):
    """Light blur inside the refilled disc so the row-to-row steps vanish."""
    r = int(rad + 3)
    x0, y0 = int(cx - r), int(cy - r)
    sub = arr[y0:y0 + 2 * r + 1, x0:x0 + 2 * r + 1].astype(np.float32)
    bl = cv2.GaussianBlur(sub, (0, 0), 1.6)
    yy, xx = np.mgrid[0:2 * r + 1, 0:2 * r + 1]
    d = np.hypot(xx + x0 - cx, yy + y0 - cy)
    w = np.clip((rad + 1 - d) / 3.0, 0, 1)[..., None]
    arr[y0:y0 + 2 * r + 1, x0:x0 + 2 * r + 1] = np.clip(sub * (1 - w) + bl * w, 0, 255).astype(np.uint8)
    return arr


def chrome_cap(rad, ss=4):
    """A brushed-chrome cone cap like the mockup's (bright sectors near 1 and 7 o'clock), with rim light and shadow."""
    size = int(np.ceil(rad * 2 + 14))
    n = size * ss
    c = n / 2.0
    yy, xx = np.mgrid[0:n, 0:n].astype(np.float32)
    dx, dy = (xx - c) / ss, (yy - c) / ss
    rho = np.hypot(dx, dy)
    th = np.arctan2(dx, -dy)  # 0 at 12 o'clock, clockwise
    rng = np.random.default_rng(7)
    brushed = np.interp(th, np.linspace(-np.pi, np.pi, 1440), rng.normal(0, 1, 1440))
    brushed = cv2.GaussianBlur(brushed.astype(np.float32), (0, 0), 0.8)
    a0 = np.radians(28.0)
    lum = 78 + 62 * np.cos(2 * (th - a0)) + 18 * np.cos(4 * (th - a0) + 0.6) + 7 * brushed
    lum *= 0.92 + 0.08 * (1 - rho / rad)                      # slightly brighter towards the tip
    edge = np.clip((rho - (rad - 2.2)) / 2.2, 0, 1)           # bevelled rim
    rim = 150 + 70 * np.cos(th + np.radians(45))              # rim light from top-left
    lum = lum * (1 - edge) + rim * edge
    lum = np.where(rho < 1.2, lum * 0.7, lum)                  # the tip
    rgb = np.stack([lum * 0.97, lum * 0.99, lum * 1.04], axis=-1)
    alpha = np.clip(rad - rho + 0.5, 0, 1)
    cap = np.dstack([np.clip(rgb, 0, 255), alpha * 255]).astype(np.uint8)
    capi = Image.fromarray(cap, "RGBA").resize((size, size), Image.LANCZOS)
    out = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    sh = Image.new("L", (size, size), 0)
    ImageDraw.Draw(sh).ellipse((size / 2 - rad, size / 2 - rad + 2.5, size / 2 + rad, size / 2 + rad + 2.5), fill=230)
    sh = sh.filter(ImageFilter.GaussianBlur(2.5))
    shadow = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    shadow.putalpha(sh)
    out.alpha_composite(shadow)
    out.alpha_composite(capi)
    return out


def draw_well_and_dots(img, cx, cy, cap_r, dot_r):
    """The black well the value arc glows in, and the white dot scale around it (-135 .. +135 degrees)."""
    ss = 4
    pad = int(dot_r + 6)
    size = 2 * pad
    layer = Image.new("RGBA", (size * ss, size * ss), (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    c = size * ss / 2.0
    well = dot_r - 3.2
    d.ellipse((c - well * ss, c - well * ss, c + well * ss, c + well * ss), fill=(4, 5, 7, 255))
    inner = well - 1.2
    d.ellipse((c - inner * ss, c - inner * ss, c + inner * ss, c + inner * ss), fill=(7, 8, 10, 255))
    n_dots = 37 if dot_r > 26 else 29
    for i in range(n_dots):
        a = np.radians(-135 + 270 * i / (n_dots - 1))
        x, y = c + np.sin(a) * dot_r * ss, c - np.cos(a) * dot_r * ss
        rr = (1.05 if i % 3 else 1.25) * ss
        d.ellipse((x - rr, y - rr, x + rr, y + rr), fill=(214, 218, 224, 235))
    layer = layer.resize((size, size), Image.LANCZOS)
    # soft dark halo where the well meets the plate
    halo = Image.new("L", (size, size), 0)
    ImageDraw.Draw(halo).ellipse((pad - well - 1.5, pad - well - 1.5, pad + well + 1.5, pad + well + 1.5), fill=150)
    halo = halo.filter(ImageFilter.GaussianBlur(1.6))
    hl = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    hl.putalpha(halo)
    img.alpha_composite(hl, (int(round(cx - pad)), int(round(cy - pad))))
    img.alpha_composite(layer, (int(round(cx - pad)), int(round(cy - pad))))


def button_body(arr, rect, lit):
    """A switch body with its printed label removed: label pixels get the body's own row + column shading (separable
    median model of the label-free pixels), so the glass gradient and the lit glow stay smooth."""
    x0, y0, x1, y1 = rect
    body = arr[y0:y1 + 1, x0:x1 + 1].astype(np.float32)
    h, w = body.shape[:2]
    ix0, iy0, ix1, iy1 = 6, 6, w - 6, h - 6
    inner = body[iy0:iy1, ix0:ix1]
    lum = inner.max(axis=2)
    base = np.median(lum)
    text = (lum > base + (35 if lit else 28)).astype(np.uint8)
    text = cv2.dilate(text, np.ones((5, 5), np.uint8)) > 0
    bgm = ~text
    rows = np.zeros((inner.shape[0], 3), np.float32)
    cols = np.zeros((inner.shape[1], 3), np.float32)
    glob = np.median(inner[bgm], axis=0)
    for y in range(inner.shape[0]):
        sel = bgm[y]
        rows[y] = np.median(inner[y][sel], axis=0) if sel.sum() > 3 else glob
    for x in range(inner.shape[1]):
        sel = bgm[:, x]
        cols[x] = np.median(inner[:, x][sel], axis=0) if sel.sum() > 3 else glob
    model = rows[:, None, :] + cols[None, :, :] - glob[None, None, :]
    rng = np.random.default_rng(3)
    model += rng.normal(0, 1.0, model.shape[:2])[..., None]
    inner[text] = model[text]
    body[iy0:iy1, ix0:ix1] = inner
    return Image.fromarray(np.clip(body, 0, 255).astype(np.uint8)).convert("RGBA")


def make_switch(src_arr, lit_rect, unlit_rect, size, label, px, pad=10, icon=None):
    w, h = size
    unlit = button_body(src_arr, unlit_rect, False).resize((w, h), Image.LANCZOS)
    lit = button_body(src_arr, lit_rect, True).resize((w, h), Image.LANCZOS)
    frames = []
    for on in (False, True):
        f = Image.new("RGBA", (w + 2 * pad, h + 2 * pad), (0, 0, 0, 0))
        if on:
            halo = Image.new("L", f.size, 0)
            ImageDraw.Draw(halo).rounded_rectangle((pad - 1, pad - 1, pad + w, pad + h), 7, fill=200)
            halo = halo.filter(ImageFilter.GaussianBlur(5))
            hl = Image.new("RGBA", f.size, (0, 220, 255, 0))
            hl.putalpha(halo.point(lambda v: v * 3 // 5))
            f.alpha_composite(hl)
            f.alpha_composite(lit, (pad, pad))
        else:
            f.alpha_composite(unlit, (pad, pad))
        if icon:
            icon(f, pad, w, h, on)
        else:
            if on:
                t = G.condensed_text(label, px, (40, 245, 255), glow=(0, 200, 255), glow_px=3)
            else:
                t = G.condensed_text(label, px, (226, 229, 233))
            G.paste_center(f, t, pad + w / 2, pad + h / 2 + 1)
        frames.append(f)
    return frames, pad


def note_icon(f, pad, w, h, on):
    ss = 4
    col = (40, 245, 255, 255) if on else (205, 210, 216, 255)
    lay = Image.new("RGBA", (f.size[0] * ss, f.size[1] * ss), (0, 0, 0, 0))
    d = ImageDraw.Draw(lay)
    cx, cy = (pad + w / 2) * ss, (pad + h / 2) * ss
    d.ellipse((cx - 9 * ss, cy + 3 * ss, cx + 1 * ss, cy + 10 * ss), fill=col)
    d.rectangle((cx - 0.4 * ss, cy - 12 * ss, cx + 1.6 * ss, cy + 7 * ss), fill=col)
    d.line((cx + 1 * ss, cy - 12 * ss, cx + 7 * ss, cy - 6 * ss), fill=col, width=int(2 * ss))
    lay = lay.resize(f.size, Image.LANCZOS)
    if on:
        g = lay.split()[3].filter(ImageFilter.GaussianBlur(3))
        gl = Image.new("RGBA", f.size, (0, 200, 255, 0))
        gl.putalpha(g)
        f.alpha_composite(gl)
    f.alpha_composite(lay)


def padlock_icon(f, pad, w, h, on):
    ss = 4
    col = (40, 245, 255, 255) if on else (226, 229, 233, 255)
    lay = Image.new("RGBA", (f.size[0] * ss, f.size[1] * ss), (0, 0, 0, 0))
    d = ImageDraw.Draw(lay)
    cx, cy = (pad + w / 2) * ss, (pad + h / 2 + 3) * ss
    bw, bh = 10 * ss, 8.5 * ss
    d.rounded_rectangle((cx - bw, cy - bh * 0.5, cx + bw, cy + bh * 1.3), radius=2 * ss, fill=col)
    # shackle: closed when locked, swung open when not
    sx = cx if on else cx + 6 * ss
    top = cy - bh * 0.5 - (12 if on else 15) * ss
    d.arc((sx - 7 * ss, top, sx + 7 * ss, top + 15 * ss), 180, 360, fill=col, width=int(2.6 * ss))
    d.line((sx - 7 * ss + 1.3 * ss, top + 7.5 * ss, sx - 7 * ss + 1.3 * ss, cy - bh * 0.5 + (0 if on else -4 * ss)), fill=col, width=int(2.6 * ss))
    d.line((sx + 7 * ss - 1.3 * ss, top + 7.5 * ss, sx + 7 * ss - 1.3 * ss, cy - bh * 0.5), fill=col, width=int(2.6 * ss))
    d.ellipse((cx - 2 * ss, cy + 1 * ss, cx + 2 * ss, cy + 5 * ss), fill=(20, 22, 26, 255))
    d.rectangle((cx - 0.8 * ss, cy + 3 * ss, cx + 0.8 * ss, cy + 8 * ss), fill=(20, 22, 26, 255))
    lay = lay.resize(f.size, Image.LANCZOS)
    if on:
        g = lay.split()[3].filter(ImageFilter.GaussianBlur(3))
        gl = Image.new("RGBA", f.size, (0, 200, 255, 0))
        gl.putalpha(g)
        f.alpha_composite(gl)
    f.alpha_composite(lay)


def fader_cap(src):
    x0, y0, x1, y1 = CAP_RECT
    cap = G.to_np(src)[y0:y1, x0:x1].astype(np.float32)
    lum = cap.mean(axis=2, keepdims=True)
    cap = np.repeat(lum, 3, axis=2) * np.array([0.98, 1.0, 1.03])
    h, w = cap.shape[:2]
    pad = 6
    out = Image.new("RGBA", (w + 2 * pad, h + 2 * pad + 4), (0, 0, 0, 0))
    m = Image.new("L", (w, h), 0)
    ImageDraw.Draw(m).rounded_rectangle((0, 0, w - 1, h - 1), 4, fill=255)
    sh = Image.new("L", out.size, 0)
    sh.paste(m, (pad, pad + 4))
    sh = sh.filter(ImageFilter.GaussianBlur(3.5))
    shadow = Image.new("RGBA", out.size, (0, 0, 0, 0))
    shadow.putalpha(sh.point(lambda v: v * 7 // 10))
    out.alpha_composite(shadow)
    capi = Image.fromarray(np.clip(cap, 0, 255).astype(np.uint8)).convert("RGBA")
    capi.putalpha(m)
    out.alpha_composite(capi, (pad, pad))
    return out, pad


def rebuild_slots(arr, src_arr):
    """Empty fader slots: the clean rows above strip 1's cap are tiled down the slot (no fill, no glow, no cap)."""
    caps_top = [644, 649, 642, 642, 653, 653, 661, 661]
    for s, cx in enumerate(SLOT_X):
        x0, x1 = int(cx - 18), int(cx + 21)
        clean0, clean1 = 622, caps_top[s] - 4
        tile = src_arr[clean0:clean1, x0:x1].copy()
        # the slot's own inner groove is plain: kill the cyan spill in the tile too
        t = tile.astype(int)
        cy = ((t[..., 2] - t[..., 0]) > 20)
        tile[cy] = (tile[cy].astype(np.float32) * 0.0 + np.array([14, 15, 18])).astype(np.uint8)
        y = clean0
        while y < SLOT_BOTTOM - 8:
            hgt = min(tile.shape[0], SLOT_BOTTOM - 8 - y)
            arr[y:y + hgt, x0:x1] = tile[:hgt]
            y += hgt
        # remaining colour spill on the slot frame and beside it
        sub = arr[SLOT_TOP - 4:SLOT_BOTTOM + 4, x0 - 4:x1 + 4].astype(int)
        m = np.zeros(arr.shape[:2], np.uint8)
        m[SLOT_TOP - 4:SLOT_BOTTOM + 4, x0 - 4:x1 + 4] = ((sub[..., 2] - sub[..., 0]) > 25) & (sub[..., 2] > 50)
        arr = G.inpaint(arr, cv2.dilate(m, np.ones((3, 3), np.uint8)), 3)
    return arr


def reprint_scales(img, arr):
    """Clears the painted fader scale numbers and prints the corrected marks, evenly spaced."""
    for cx in SLOT_X:
        x0, x1 = int(cx + 21), int(cx + 49)
        m = np.zeros(arr.shape[:2], np.uint8)
        sub = arr[622:816, x0:x1].astype(int)
        m[622:816, x0:x1] = sub.max(axis=2) > 60
        arr = G.inpaint(arr, cv2.dilate(m, np.ones((5, 5), np.uint8)), 4)
    img = Image.fromarray(arr).convert("RGBA")
    d = ImageDraw.Draw(img)
    for cx in SLOT_X:
        for k, lab in enumerate(MARKS):
            y = Y_MARK_TOP + (Y_MARK_BOTTOM - Y_MARK_TOP) * k / 7.0
            d.line((cx + 22, y, cx + 26, y), fill=(160, 164, 170, 255), width=2)
            t = G.condensed_text(lab, 15, (226, 229, 233), squeeze=0.82)
            img.alpha_composite(t, (int(round(cx + 28)), int(round(y - t.size[1] / 2))))
    return img


def build_background(src):
    rng = np.random.default_rng(11)
    src_arr = G.to_np(src)
    arr = src_arr.copy()
    # ---- knobs out
    for name, (cx, cy), g in KNOBS:
        cap_r, dot_r = CAP[g]
        arr = disc_fill(arr, cx, cy, dot_r + 4.5, rng)
        arr = smooth_disc(arr, cx, cy, dot_r + 4.5)
    # ---- readouts: clear the printed values inside the boxes
    for name, (x0, y0, x1, y1) in READ.items():
        m = np.zeros(arr.shape[:2], np.uint8)
        sub = arr[y0 - 1:y1 + 2, x0 - 2:x1 + 3].astype(int)
        m[y0 - 1:y1 + 2, x0 - 2:x1 + 3] = sub.max(axis=2) > 95
        m = cv2.dilate(m, np.ones((3, 3), np.uint8))
        m[:y0 - 2, :] = 0
        m[y1 + 3:, :] = 0
        arr = G.inpaint(arr, m, 3)
    arr = G.inpaint(arr, G.bright_mask(arr, AB_TEXT, 255, 0), 3)  # nothing to remove: A/B stays printed
    # ---- faders and meters
    arr = rebuild_slots(arr, src_arr)
    for bars in METERS:
        for (x0, y0, x1, y1) in bars:
            arr[y0:y1 + 1, x0:x1 + 1] = (7, 8, 10)
    img = reprint_scales(None, arr)
    # ---- knobs back in: well, dot scale, chrome cap (static)
    caps = {}
    for g, (cap_r, dot_r) in CAP.items():
        caps[g] = chrome_cap(cap_r)
    for name, (cx, cy), g in KNOBS:
        cap_r, dot_r = CAP[g]
        draw_well_and_dots(img, cx, cy, cap_r, dot_r)
        cap = caps[g]
        img.alpha_composite(cap, (int(round(cx - cap.size[0] / 2)), int(round(cy - cap.size[1] / 2))))
    # meter LED slots: faint unlit segments
    d = ImageDraw.Draw(img)
    for bars in METERS:
        for (x0, y0, x1, y1) in bars:
            d.rectangle((x0, y0, x1, y1), outline=(36, 40, 48, 255))
            for y in range(y0 + 2, y1 - 1, 3):
                d.line((x0 + 2, y, x1 - 2, y), fill=(16, 18, 21, 255))
    # ---- art fix: the reverb editor's fifth knob is SIZE, not "HUGE DECAY"
    arr = G.to_np(img)
    m = np.zeros(arr.shape[:2], np.uint8)
    sub = arr[400:418, 1008:1100].astype(int)
    m[400:418, 1008:1100] = sub.max(axis=2) > 70
    arr = G.inpaint(arr, cv2.dilate(m, np.ones((5, 5), np.uint8)), 4)
    # scale ends "0.1" / "30" under SIZE -> "50%" / "200%"
    for box in ((1018, 482, 1040, 497), (1066, 482, 1090, 497)):
        m = np.zeros(arr.shape[:2], np.uint8)
        sub = arr[box[1]:box[3], box[0]:box[2]].astype(int)
        m[box[1]:box[3], box[0]:box[2]] = sub.max(axis=2) > 70
        arr = G.inpaint(arr, cv2.dilate(m, np.ones((3, 3), np.uint8)), 3)
    img = Image.fromarray(arr).convert("RGBA")
    G.paste_center(img, G.condensed_text("SIZE", 16, (232, 235, 238), squeeze=0.86), 1052, 409)
    G.paste_center(img, G.condensed_text("50%", 13, (226, 229, 233), squeeze=0.84), 1030, 490)
    G.paste_center(img, G.condensed_text("200%", 13, (226, 229, 233), squeeze=0.84), 1077, 490)
    return img


def scaled(img, f=S):
    return img.resize((max(1, round(img.size[0] * f)), max(1, round(img.size[1] * f))), Image.LANCZOS)


def ed(v):
    return v * S


def main():
    preview = sys.argv[sys.argv.index("--preview") + 1] if "--preview" in sys.argv else None
    os.makedirs(OUT, exist_ok=True)
    src = Image.open(SRC).convert("RGBA")
    src_arr = G.to_np(src)
    W, H = round(src.size[0] * S), round(src.size[1] * S)
    bg = build_background(src)
    items = []
    sprites = {}  # name -> (frames, pad, rect)

    def add_switch(name, frames, pad, rect, fname):
        fs = [scaled(f) for f in frames]
        A.vstrip(fs).save(os.path.join(OUT, fname), optimize=True)
        x0, y0 = rect[0], rect[1]
        items.append((name, ed(x0 - pad), ed(y0 - pad), fs[0].size[0], fs[0].size[1]))
        sprites[name] = (fs, ed(x0 - pad), ed(y0 - pad))

    # tabs (lit body from DUAL ECHO / PLATE, unlit from TRIGGER ECHO / ROOM)
    for i, (lab, rect) in enumerate(DELAY_TABS):
        w, h = rect[2] - rect[0] + 1, rect[3] - rect[1] + 1
        frames, pad = make_switch(src_arr, DELAY_TABS[0][1], DELAY_TABS[1][1], (w, h), lab, 19)
        add_switch("DelayTab%d" % i, frames, pad, rect, "tab_delay%d.png" % i)
    for i, (lab, rect) in enumerate(REVERB_TABS):
        w, h = rect[2] - rect[0] + 1, rect[3] - rect[1] + 1
        frames, pad = make_switch(src_arr, REVERB_TABS[0][1], REVERB_TABS[1][1], (w, h), lab, 19)
        add_switch("ReverbTab%d" % i, frames, pad, rect, "tab_reverb%d.png" % i)
    # switches: lit bodies from ON / EN, unlit from MANUAL / SOLO
    made = {}
    for name, (lab, rect) in BUTTONS.items():
        w, h = rect[2] - rect[0] + 1, rect[3] - rect[1] + 1
        small = name.startswith(("En", "Solo", "Mute"))
        lit_src = BUTTONS["En0"][1] if small else BUTTONS["TrigOn"][1]
        unlit_src = BUTTONS["Solo0"][1] if small else BUTTONS["TrigManual"][1]
        key = (lab, w, h)
        if key not in made:
            made[key] = make_switch(src_arr, lit_src, unlit_src, (w, h), lab, 16 if small else (15 if len(lab) > 4 else 17))
        frames, pad = made[key]
        fname = "btn_%s.png" % lab.lower().replace(" ", "").replace(".", "")  # one sprite per label (same size each)
        fs = [scaled(f) for f in frames]
        A.vstrip(fs).save(os.path.join(OUT, fname), optimize=True)
        items.append(("Btn" + name, ed(rect[0] - pad), ed(rect[1] - pad), fs[0].size[0], fs[0].size[1]))
        sprites["Btn" + name] = (fs, ed(rect[0] - pad), ed(rect[1] - pad))
    frames, pad = make_switch(src_arr, SYNC, BUTTONS["TrigManual"][1], (SYNC[2] - SYNC[0] + 1, SYNC[3] - SYNC[1] + 1), "", 16, icon=note_icon)
    add_switch("BtnSync", frames, pad, SYNC, "btn_sync.png")
    frames, pad = make_switch(src_arr, BUTTONS["TrigOn"][1], LOCK, (LOCK[2] - LOCK[0] + 1, LOCK[3] - LOCK[1] + 1), "", 16, icon=padlock_icon)
    add_switch("BtnLock", frames, pad, LOCK, "btn_lock.png")
    # master bypass: as in GraphicForge (lit = processing, dark = bypassed)
    G.MASTER = MASTER
    mframes, mpad = G.master_sprites(src)
    ms = [scaled(f) for f in mframes]
    A.vstrip(ms).save(os.path.join(OUT, "btn_master.png"), optimize=True)
    items.append(("BtnMaster", ed(MASTER[0] - mpad), ed(MASTER[1] - mpad), ms[0].size[0], ms[0].size[1]))

    # plate: every switch unlit (frame 0) printed in, master button area cleared of its painted glow
    arr = G.to_np(bg)
    m = np.zeros(arr.shape[:2], np.uint8)
    x0, y0, x1, y1 = MASTER
    sub = arr[y0 - 14:y1 + 14, x0 - 14:x1 + 14].astype(int)
    m[y0 - 14:y1 + 14, x0 - 14:x1 + 14] = ((sub[..., 2] - sub[..., 0]) > 25)
    for name, (lab, rect) in list(BUTTONS.items()) + [("Sync", ("", SYNC)), ("Lock", ("", LOCK))]:
        bx0, by0, bx1, by1 = rect
        sub = arr[by0 - 12:by1 + 12, bx0 - 12:bx1 + 12].astype(int)
        m[by0 - 12:by1 + 12, bx0 - 12:bx1 + 12] |= (((sub[..., 2] - sub[..., 0]) > 30) & (sub[..., 1] > 60)).astype(np.uint8)
    for lab, rect in DELAY_TABS + REVERB_TABS:
        bx0, by0, bx1, by1 = rect
        sub = arr[by0 - 10:by1 + 10, bx0 - 10:bx1 + 10].astype(int)
        m[by0 - 10:by1 + 10, bx0 - 10:bx1 + 10] |= (((sub[..., 2] - sub[..., 0]) > 30) & (sub[..., 1] > 60)).astype(np.uint8)
    arr = G.inpaint(arr, cv2.dilate(m, np.ones((3, 3), np.uint8)), 4)
    bg = Image.fromarray(arr).convert("RGBA")
    bgs = bg.resize((W, H), Image.LANCZOS)
    for fs, x, y in sprites.values():
        bgs.alpha_composite(fs[0], (int(round(x)), int(round(y))))
    bgs.convert("RGB").save(os.path.join(OUT, "depthmatrix_bg.png"), optimize=True)

    cap, cap_pad = fader_cap(src)
    caps = scaled(cap)
    caps.save(os.path.join(OUT, "fader_cap.png"), optimize=True)
    for s, cx in enumerate(SLOT_X):
        items.append(("Fader%d" % s, ed(cx) - caps.size[0] / 2, ed(SLOT_TOP - 6), caps.size[0], ed(SLOT_BOTTOM + 4) - ed(SLOT_TOP - 6)))
    for name, (cx, cy), g in KNOBS:
        cap_r, dot_r = CAP[g]
        r = ed(dot_r + 2)
        items.append(("Knob" + name, ed(cx) - r, ed(cy) - r, 2 * r, 2 * r))
    for name, (x0, y0, x1, y1) in READ.items():
        pw, ph = BOX_PAD.get(name, (8, 5))
        items.append(("Read" + name, ed(x0 - pw), ed(y0 - ph), ed(x1 - x0 + 2 * pw), ed(y1 - y0 + 2 * ph)))
    for i, bars in enumerate(METERS):
        for j, (x0, y0, x1, y1) in enumerate(bars):
            items.append(("Meter%d%d" % (i, j), ed(x0), ed(y0), ed(x1 - x0 + 1), ed(y1 - y0 + 1)))
    for name, (x0, y0, x1, y1) in HOTSPOTS.items():
        items.append((name, ed(x0), ed(y0), ed(x1 - x0), ed(y1 - y0)))
    A.write_layout_header(LAYOUT, "hem::dmatrix::layout", items, (W, H))
    with open(LAYOUT, "a", newline="\n") as fh:
        fh.write("\nnamespace hem::dmatrix::layout {\n")
        fh.write("inline constexpr double kCapPad = %.3f;          // transparent shadow margin around the fader cap sprite\n" % (cap_pad * S))
        fh.write("inline constexpr double kSlotX[8] = {%s};\n" % ", ".join("%.3f" % ed(c) for c in SLOT_X))
        fh.write("inline constexpr double kFaderYTop = %.3f, kFaderYMark48 = %.3f; // +12 and -48 rows\n" % (ed(Y_MARK_TOP), ed(Y_MARK_BOTTOM)))
        fh.write("inline constexpr double kSlotBottom = %.3f;\n" % ed(SLOT_BOTTOM - 10))
        fh.write("// knob caps: radius of the cap and of the dot scale, per knob kind (the arc glows in the well between)\n")
        for g, (cr, dr) in CAP.items():
            fh.write("inline constexpr double kCap_%s = %.3f, kDots_%s = %.3f;\n" % (g, ed(cr), g, ed(dr)))
        fh.write("// meter rows: printed dBFS marks (0, -6, -12, -24, -48) per meter\n")
        for i, marks in enumerate(METER_MARKS):
            fh.write("inline constexpr double kMeterMarkY%d[5] = {%s};\n" % (i, ", ".join("%.3f" % ed(y) for _, y in marks)))
        fh.write("inline constexpr double kMeterMarkDb[5] = {0.0, -6.0, -12.0, -24.0, -48.0};\n")
        fh.write("// exact knob centres (the Rects above are rounded)\n")
        fh.write("struct Pt { double x, y; };\n")
        for name, (cx, cy), g in KNOBS:
            fh.write("inline constexpr Pt kC%s{%.3f, %.3f};\n" % (name, ed(cx), ed(cy)))
        fh.write("} // namespace hem::dmatrix::layout\n")
    if preview:
        pv = bgs.copy()
        for name in ("DelayTab0", "ReverbTab0", "BtnTrigOn", "BtnTrigAuto", "BtnVso1", "BtnSync", "BtnEn0", "BtnEn1", "BtnEn2",
                     "BtnEn3", "BtnEn4", "BtnEn5", "BtnEn6", "BtnEn7"):
            fs, x, y = sprites[name]
            pv.alpha_composite(fs[1], (int(round(x)), int(round(y))))
        pv.alpha_composite(ms[1], (int(round(ed(MASTER[0] - mpad))), int(round(ed(MASTER[1] - mpad)))))
        for s, cx in enumerate(SLOT_X):
            y = ed(Y_MARK_TOP + (Y_MARK_BOTTOM - Y_MARK_TOP) * 2 / 7.0)
            pv.alpha_composite(caps, (int(round(ed(cx) - caps.size[0] / 2)), int(round(y - caps.size[1] / 2 + cap_pad * S - 2))))
        pv.convert("RGB").save(preview)
    print("depthmatrix assets written:", W, "x", H)


if __name__ == "__main__":
    main()

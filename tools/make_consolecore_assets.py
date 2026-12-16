#!/usr/bin/env python3
# HEM ConsoleCore - builds the editor resources from Steve's faceplate mockup.
# Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#
#   python3 tools/make_consolecore_assets.py [--preview out.png]
# Needs: Pillow, numpy, opencv-python-headless (build time only, never shipped).
# Input : art/mixing/consolecore_mockup.png (1672 x 941, the AI mockup with every control painted in)
# Output: plugins/consolecore/resource/*.png and plugins/consolecore/source/ConsoleCoreLayout.h
#
# What happens to the mockup (Steve: "remove the knobs, sliders, meters, cut them out, drop them back in"):
#   - all 23 knobs: painted caps, value arcs, pointers and dot scales removed; each knob comes back as a chrome cap in
#     a black well with a fresh dot scale. The editor draws the live glowing arc and pointer at the real value.
#   - every painted value (25 readout boxes, the preset name) is cleared; the editor prints the real values
#   - the OUTPUT fader (cap, glowing fill, meter) is removed and the slot rebuilt empty; the cap is cut out once and
#     drawn live, smaller so its whole travel fits above the readout; the scale is reprinted evenly
#     (the mockup spaced +18 .. -36 unevenly)
#   - both GR meters are emptied; the editor lights them from the real gain reduction
#   - the VU meter: the painted scale was wrong (-30 .. -1, then "0" twice, +1, +3) and the needle frozen; the face is
#     cleaned and a correct VU scale (-20 .. +3, red from 0) printed; the editor swings the needle with VU ballistics
#   - the plaque over the VU said "PRESET" (nothing to do with the meter): it becomes the CLIP lamp
#   - every switch is rebuilt unlit in the plate; lit / unlit sprites with rendered labels are made here
#   - the SIGNAL ORDER tiles are cut out as four sprites so the editor can drag them into any order
#   - art fixes: "MIC GAIN" becomes "PRE DRIVE" (a plugin has no mic input: it drives the preamp's analog stage);
#     REVERSE's polarity sign becomes "L/R" (it swaps left and right; polarity lives on the INPUT)
import os
import sys

import cv2
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hem_art as A  # noqa: E402
import make_graphicforge_assets as G  # noqa: E402
import make_depthmatrix_assets as D  # noqa: E402

SRC = os.path.join(A.ROOT, "art", "mixing", "consolecore_mockup.png")
OUT = os.path.join(A.ROOT, "plugins", "consolecore", "resource")
LAYOUT = os.path.join(A.ROOT, "plugins", "consolecore", "source", "ConsoleCoreLayout.h")
S = 0.75  # editor = mockup x 0.75 (1254 x 706)

# ---- knobs (centre measured: Hough circle on the cap, sub-pixel edge fit), sizes per kind (cap radius, dot ring)
CAP = {"big": (32.6, 40.2), "cmp": (30.2, 36.6), "sm": (27.8, 34.6)}
KNOBS = [
    ("LineGain", (103.6, 256.5), "big"), ("Drive", (253.2, 256.7), "big"), ("Thd", (102.3, 429.6), "big"),
    ("Hp", (100.9, 603.5), "big"), ("Lp", (253.0, 602.7), "big"),
    ("CompThresh", (479.3, 296.6), "cmp"), ("CompRatio", (574.9, 297.2), "cmp"), ("CompRelease", (772.3, 296.7), "cmp"),
    ("GateThresh", (530.1, 542.2), "sm"), ("GateRange", (618.4, 541.8), "sm"), ("GateRelease", (785.9, 541.9), "sm"),
    ("LfFreq", (908.5, 285.6), "sm"), ("LfGain", (1008.9, 285.7), "sm"), ("HmfFreq", (1117.6, 286.1), "sm"),
    ("HmfGain", (1205.1, 285.3), "sm"), ("HmfQ", (1285.4, 285.5), "sm"),
    ("LmfFreq", (893.5, 545.0), "sm"), ("LmfGain", (963.5, 542.9), "sm"), ("LmfQ", (1029.5, 542.9), "sm"),
    ("HfFreq", (1120.5, 545.0), "sm"), ("HfGain", (1208.2, 543.5), "sm"),
    ("Width", (1548.0, 246.5), "big"), ("Protect", (1549.1, 514.3), "big"),
]

# ---- value readout boxes (outer rect incl. the box border; the text is cleared inside, the border stays)
READ = {
    "LineGain": (61, 318, 153, 341), "Drive": (211, 318, 303, 342), "Thd": (62, 483, 152, 506), "Hp": (60, 661, 151, 685),
    "Lp": (210, 661, 303, 685), "CompThresh": (440, 358, 518, 382), "CompRatio": (539, 358, 618, 382), "CompRelease": (738, 358, 817, 382),
    "GateThresh": (497, 602, 568, 626), "GateRange": (587, 602, 657, 626), "GateRelease": (753, 602, 820, 626),
    "LfFreq": (870, 343, 948, 365), "LfGain": (974, 343, 1050, 365), "HmfFreq": (1087, 343, 1159, 366), "HmfGain": (1173, 343, 1241, 366),
    "HmfQ": (1254, 343, 1314, 366), "LmfFreq": (860, 603, 923, 626), "LmfGain": (936, 602, 996, 626), "LmfQ": (1008, 603, 1056, 626),
    "HfFreq": (1087, 603, 1160, 626), "HfGain": (1174, 603, 1246, 626), "Width": (1508, 303, 1595, 326), "Protect": (1506, 568, 1594, 590),
    "Output": (1360, 575, 1451, 599), "Preset": (1190, 79, 1316, 107),
}

# ---- switches: name -> (labels (unlit, lit), rect, style). style "t" = tall body (lit ON / unlit OFF from the
#      compressor's FAST ATTACK pair), "s" = small body (lit A / unlit B from EQ CHARACTER)
BUTTONS = {
    "Pad": (("-20 dB", "-20 dB"), (184, 441, 234, 475), "s"),
    "Polarity": (("Ø", "Ø"), (261, 441, 316, 477), "s"),
    "SplitOn": (("ON", "ON"), (74, 740, 171, 783), "t"), "SplitOff": (("OFF", "OFF"), (186, 739, 284, 782), "t"),
    "CompFastOn": (("ON", "ON"), (638, 259, 715, 303), "t"), "CompFastOff": (("OFF", "OFF"), (639, 309, 715, 352), "t"),
    "GateFastOn": (("ON", "ON"), (668, 508, 739, 551), "t"), "GateFastOff": (("OFF", "OFF"), (668, 556, 739, 599), "t"),
    "Gate": (("GATE", "GATE"), (430, 511, 486, 555), "s"), "Expand": (("EXPAND", "EXPAND"), (430, 567, 486, 610), "s"),
    "DynEnable": (("OFF", "ON"), (395, 727, 495, 771), "t"), "PostEq": (("OFF", "ON"), (558, 727, 648, 773), "t"),
    "ExtSc": (("OFF", "ON"), (705, 727, 794, 773), "t"),
    "LfShelf": (("SHELF", "SHELF"), (903, 379, 973, 416), "s"), "LfBell": (("BELL", "BELL"), (983, 379, 1051, 415), "s"),
    "HfShelf": (("SHELF", "SHELF"), (1253, 521, 1316, 557), "s"), "HfBell": (("BELL", "BELL"), (1255, 566, 1315, 602), "s"),
    "CharA": (("A", "A"), (869, 728, 922, 771), "s"), "CharB": (("B", "B"), (928, 728, 976, 771), "s"),
    "EqSolo": (("OFF", "ON"), (1010, 727, 1090, 773), "t"), "EqEnable": (("OFF", "ON"), (1129, 727, 1211, 771), "t"),
    "EqToSc": (("OFF", "ON"), (1237, 727, 1316, 773), "t"),
    "Reverse": (("L/R", "L/R"), (1482, 376, 1537, 419), "s"), "MaxWidth": (("MW", "MW"), (1568, 377, 1623, 420), "s"),
    "VuIn": (("IN", "IN"), (1363, 649, 1432, 691), "t"), "VuOut": (("OUT", "OUT"), (1443, 649, 1514, 690), "t"),
    "ClipReset": (("RESET", "RESET"), (1548, 648, 1626, 692), "t"),
    "Classic": (("CLASSIC", "CLASSIC"), (1354, 745, 1433, 789), "t"), "Extended": (("EXTENDED", "EXTENDED"), (1440, 745, 1515, 789), "t"),
    "RoutePre": (("PRE", "PRE"), (645, 864, 699, 901), "s"), "RouteIns": (("INS", "INS"), (710, 864, 764, 902), "s"),
    "RoutePost": (("POST", "POST"), (772, 864, 832, 902), "s"),
    "ScInt": (("INT", "INT"), (871, 867, 921, 904), "s"), "ScExt": (("EXT", "EXT"), (931, 867, 981, 904), "s"),
}
LIT_T, UNLIT_T = (638, 259, 715, 303), (639, 309, 711, 352)
LIT_S, UNLIT_S = (869, 728, 922, 771), (930, 731, 974, 768)
MASTER = (1543, 744, 1617, 794)

# ---- SIGNAL ORDER tiles (FILTER, DYNAMICS, EQ, OUTPUT) and their four slots
TILES = [(79, 849, 183, 910), (223, 849, 325, 912), (356, 850, 458, 915), (495, 850, 599, 910)]
TILE_PAD = 9
ORDER_BAND = (60, 843, 615, 920)

# ---- OUTPUT fader: slot, cap, scale
SLOT = (1368, 212, 1405, 566)
SLOT_CX = 1386.5
CAP_SRC = (1371, 311, 1403, 378)
CAP_H = 46                      # the cap is redrawn smaller (the mockup's 66 px cap ran over the readout at the bottom)
FADER_TOP, FADER_BOTTOM = 241.0, 537.0   # cap centre at the top (+18) and at the bottom (silence)
MARK_BOTTOM_POS = 0.06                   # position of the -36 mark (ConsoleCoreParams.h kFaderMarkBottom)
MARKS = ["+18", "+12", "+6", "0", "-6", "-12", "-18", "-24", "-36"]
SCALE_CLEAR = (1403, 212, 1458, 568)

# ---- GR meters (LED columns): comp, gate; printed marks 0 -6 -12 -18 -24
GR = [(361, 250, 388, 393), (362, 498, 388, 646)]
GR_MARKS = [[262.7, 292.7, 321.7, 349.3, 377.3], [509.5, 539.5, 569.0, 599.0, 628.0]]

# ---- VU
VU_FACE = (1051, 831, 1589, 913)
VU_SCREWS = [(1082, 893), (1560, 893)]
VU_PIVOT = (1320.0, 1302.0)
VU_R = 440.0                    # scale arc radius
VU_SWEEP = 26.0                 # degrees either side of straight up
VU_MARKS = [-20, -10, -7, -5, -3, -2, -1, 0, 1, 2, 3]
PLAQUE = (1013, 823, 1074, 847)
CLIP_LAMP = (1063.0, 835.0)

HOTSPOTS = {"HotPrev": (1163, 79, 1188, 108), "HotNext": (1318, 79, 1343, 108), "PresetName": (1190, 79, 1316, 107),
            "HotSave": (1351, 77, 1390, 108), "HotAB": (1394, 77, 1433, 108), "HotUndo": (1437, 77, 1478, 108),
            "HotRedo": (1481, 77, 1520, 108), "HotHelp": (1522, 77, 1554, 108), "HotHelpText": (1488, 26, 1534, 50)}


def vu_angle(db):
    """Needle angle (degrees, 0 = straight up) for a VU reading: deflection follows the signal voltage like a real VU."""
    lo, hi = 10 ** (-20 / 20.0), 10 ** (3 / 20.0)
    f = (10 ** (max(-20.0, min(3.0, db)) / 20.0) - lo) / (hi - lo)
    return -VU_SWEEP + 2 * VU_SWEEP * f


def make_switch2(src_arr, lit_rect, unlit_rect, size, labels, px, pad=10):
    """Like the DepthMatrix switches, with a different label for the unlit and the lit frame."""
    w, h = size
    unlit = D.button_body(src_arr, unlit_rect, False).resize((w, h), Image.LANCZOS)
    lit = D.button_body(src_arr, lit_rect, True).resize((w, h), Image.LANCZOS)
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
            t = G.condensed_text(labels[1], px, (40, 245, 255), glow=(0, 200, 255), glow_px=3)
        else:
            f.alpha_composite(unlit, (pad, pad))
            t = G.condensed_text(labels[0], px, (226, 229, 233))
        G.paste_center(f, t, pad + w / 2, pad + h / 2 + 1)
        frames.append(f)
    return frames, pad


def plain_rows(arr, band, holes, rng, grain=1.3):
    """Rebuilds plate rows inside `holes` from the row's own median over the band (outside the holes)."""
    x0, y0, x1, y1 = band
    keep = np.ones((y1 - y0, x1 - x0), bool)
    for hx0, hy0, hx1, hy1 in holes:
        keep[max(0, hy0 - y0):max(0, hy1 - y0 + 1), max(0, hx0 - x0):max(0, hx1 - x0 + 1)] = False
    sub = arr[y0:y1, x0:x1].astype(np.float32)
    for yy in range(y1 - y0):
        sel = keep[yy]
        lv = sub[yy].mean(axis=1)
        ok = sel & (lv < np.percentile(lv[sel], 55) + 2) if sel.sum() > 5 else sel
        med = np.median(sub[yy][ok], axis=0) if ok.sum() > 3 else np.median(sub[yy], axis=0)
        for hx0, hy0, hx1, hy1 in holes:
            if hy0 <= yy + y0 <= hy1:
                n = hx1 - hx0 + 1
                arr[yy + y0, hx0:hx1 + 1] = np.clip(med[None, :] + rng.normal(0, grain, (n, 1)), 0, 255)
    return arr


def clear_text(arr, rect, inset=4, thr=95):
    x0, y0, x1, y1 = rect
    m = np.zeros(arr.shape[:2], np.uint8)
    sub = arr[y0 + inset:y1 - inset + 1, x0 + inset:x1 - inset + 1].astype(int)
    m[y0 + inset:y1 - inset + 1, x0 + inset:x1 - inset + 1] = sub.max(axis=2) > thr
    m = cv2.dilate(m, np.ones((3, 3), np.uint8))
    m[:y0 + 2, :] = 0
    m[y1 - 1:, :] = 0
    m[:, :x0 + 2] = 0
    m[:, x1 - 1:] = 0
    return G.inpaint(arr, m, 3)


def relabel(arr, box, thr=70):
    x0, y0, x1, y1 = box
    m = np.zeros(arr.shape[:2], np.uint8)
    sub = arr[y0:y1, x0:x1].astype(int)
    m[y0:y1, x0:x1] = sub.max(axis=2) > thr
    return G.inpaint(arr, cv2.dilate(m, np.ones((5, 5), np.uint8)), 4)


def build_slot(img):
    """Empty fader slot: a dark recessed track with a centre groove and a thin meter channel on its left."""
    x0, y0, x1, y1 = SLOT
    d = ImageDraw.Draw(img)
    d.rounded_rectangle((x0, y0, x1, y1), 5, fill=(9, 10, 12, 255), outline=(42, 48, 60, 255), width=2)
    d.rounded_rectangle((x0 + 3, y0 + 3, x1 - 3, y1 - 3), 4, fill=(6, 7, 9, 255))
    # meter channel (left) and fill groove (centre), unlit
    d.rectangle((x0 + 5, y0 + 8, x0 + 10, y1 - 8), fill=(13, 15, 18, 255))
    for y in range(y0 + 9, y1 - 8, 3):
        d.line((x0 + 6, y, x0 + 9, y), fill=(20, 23, 27, 255))
    d.rectangle((SLOT_CX - 5, y0 + 8, SLOT_CX + 6, y1 - 8), fill=(11, 12, 15, 255))
    d.line((SLOT_CX, y0 + 10, SLOT_CX, y1 - 10), fill=(24, 27, 32, 255), width=1)


def print_scale(img):
    d = ImageDraw.Draw(img)
    span = FADER_BOTTOM - FADER_TOP
    y_top, y_bot = FADER_TOP, FADER_BOTTOM - MARK_BOTTOM_POS * span
    for k, lab in enumerate(MARKS):
        y = y_top + (y_bot - y_top) * k / (len(MARKS) - 1)
        d.line((1407, y, 1416, y), fill=(200, 204, 210, 255), width=2)
        if k < len(MARKS) - 1:
            for j in range(1, 3):
                yy = y + (y_bot - y_top) / (len(MARKS) - 1) * j / 3.0
                d.line((1408, yy, 1412, yy), fill=(110, 114, 120, 255), width=1)
        t = G.condensed_text(lab, 17, (232, 235, 238), squeeze=0.84)
        img.alpha_composite(t, (1419, int(round(y - t.size[1] / 2))))
    return y_top, y_bot


def build_gr(img):
    d = ImageDraw.Draw(img)
    for x0, y0, x1, y1 in GR:
        d.rectangle((x0, y0, x1, y1), fill=(8, 9, 11, 255), outline=(40, 45, 54, 255))
        for k in range(12):
            sy0 = y0 + 3 + k * (y1 - y0 - 5) / 12.0
            sy1 = sy0 + (y1 - y0 - 5) / 12.0 - 2
            d.rectangle((x0 + 3, sy0, x1 - 3, sy1), fill=(18, 20, 24, 255))


def build_vu(arr):
    """A clean VU face: the cream is rebuilt from a smooth model of the mockup's own face colour (fitted on the clean
    cream only), so the scale, needle, red band and text are gone and the face is one even, softly shaded card."""
    x0, y0, x1, y1 = VU_FACE
    fx0, fy0, fx1, fy1 = x0 + 3, y0 + 3, x1 - 3, y1 + 1
    sub = arr[fy0:fy1, fx0:fx1].astype(np.float64)
    lum = sub.mean(axis=2)
    clean = (lum > 185) & ((sub[..., 0] - sub[..., 1]) < 45)
    clean = cv2.erode(clean.astype(np.uint8), np.ones((5, 5), np.uint8)) > 0
    h, w = lum.shape
    yy, xx = np.mgrid[0:h, 0:w]
    u, v = xx / w - 0.5, yy / h - 0.5
    basis = np.stack([np.ones_like(u), u, v, u * u, v * v, u * v, u ** 4, v ** 4, u * u * v], axis=-1)
    Bm = basis[clean]
    model = np.zeros_like(sub)
    for c in range(3):
        coef, *_ = np.linalg.lstsq(Bm, sub[..., c][clean], rcond=None)
        model[..., c] = basis @ coef
    rng = np.random.default_rng(5)
    model += rng.normal(0, 1.2, (h, w))[..., None]
    out = arr.copy()
    out[fy0:fy1, fx0:fx1] = np.clip(model, 0, 255).astype(np.uint8)
    for sx, sy in VU_SCREWS:  # the two small screws stay (round cut, soft edge)
        r = 9
        py, px = np.mgrid[sy - r:sy + r + 1, sx - r:sx + r + 1]
        wgt = np.clip((7.5 - np.hypot(px - sx, py - sy)) / 2.0, 0, 1)[..., None]
        blk = out[sy - r:sy + r + 1, sx - r:sx + r + 1].astype(np.float64)
        org = arr[sy - r:sy + r + 1, sx - r:sx + r + 1].astype(np.float64)
        out[sy - r:sy + r + 1, sx - r:sx + r + 1] = np.clip(blk * (1 - wgt) + org * wgt, 0, 255).astype(np.uint8)
    return out


def print_vu(img):
    """A correct VU scale on the cleaned face: -20 .. +3 VU on an arc, red from 0 VU up."""
    ss = 4
    x0, y0, x1, y1 = VU_FACE
    w, h = x1 - x0, y1 - y0
    lay = Image.new("RGBA", (w * ss, h * ss), (0, 0, 0, 0))
    d = ImageDraw.Draw(lay)
    px, py = (VU_PIVOT[0] - x0) * ss, (VU_PIVOT[1] - y0) * ss
    ink, red = (26, 22, 18, 255), (200, 22, 18, 255)

    def pt(deg, r):
        a = np.radians(deg)
        return px + np.sin(a) * r * ss, py - np.cos(a) * r * ss

    def arc(d0, d1, r, col, wid):
        pts = [pt(a, r) for a in np.linspace(d0, d1, 120)]
        d.line(pts, fill=col, width=int(wid * ss))
    a0, a1 = vu_angle(-20), vu_angle(3)
    a_zero = vu_angle(0)
    arc(a0, a_zero, VU_R, ink, 1.6)
    # red band from 0 VU to +3
    for r in np.arange(VU_R, VU_R + 5.5, 0.5):
        arc(a_zero, a1, r, red, 1.0)
    for db in VU_MARKS:
        a = vu_angle(db)
        col = red if db > 0 else ink
        d.line([pt(a, VU_R), pt(a, VU_R + 9)], fill=col, width=int(1.8 * ss))
    for db in (-15, -4):  # minor ticks
        a = vu_angle(db)
        d.line([pt(a, VU_R), pt(a, VU_R + 5)], fill=ink, width=int(1.2 * ss))
    lay = lay.resize((w, h), Image.LANCZOS)
    img.alpha_composite(lay, (x0, y0))
    for db in VU_MARKS:
        a = vu_angle(db)
        lx, ly = VU_PIVOT[0] + np.sin(np.radians(a)) * (VU_R + 20), VU_PIVOT[1] - np.cos(np.radians(a)) * (VU_R + 20)
        lab = ("%d" % abs(db)) if db != 0 else "0"
        if db > 0:
            lab = "+" + lab
        col = (200, 22, 18) if db > 0 else (30, 26, 22)
        t = G.condensed_text(lab, 15, col, squeeze=0.84)
        G.paste_center(img, t, lx, ly)
    G.paste_center(img, G.condensed_text("–", 17, (30, 26, 22)), x0 + 40, y0 + 22)
    G.paste_center(img, G.condensed_text("+", 17, (200, 22, 18)), x1 - 40, y0 + 22)
    G.paste_center(img, G.condensed_text("VU", 34, (30, 26, 22), squeeze=0.9), 1322, 893)


def build_background(src):
    rng = np.random.default_rng(11)
    src_arr = G.to_np(src)
    arr = src_arr.copy()
    # ---- knobs out (two passes: the second refills from neighbours that are clean by then)
    for _ in range(2):
        for name, (cx, cy), g in KNOBS:
            cap_r, dot_r = CAP[g]
            arr = D.disc_fill(arr, cx, cy, dot_r + 5.0, rng)
    for name, (cx, cy), g in KNOBS:
        arr = D.smooth_disc(arr, cx, cy, CAP[g][1] + 5.0)
    # the printed unit (dB / Hz / % / ms) under each knob and the scale-end numbers sit inside the erased disc, in the
    # dot ring's gap at the bottom: put them back from the mockup (white print only, never the coloured arc glow)
    for name, (cx, cy), g in KNOBS:
        cap_r, dot_r = CAP[g]
        r = dot_r + 5.0
        y0, y1, x0, x1 = int(cy), int(cy + r + 2), int(cx - r - 2), int(cx + r + 3)
        yy, xx = np.mgrid[y0:y1, x0:x1]
        dist = np.hypot(xx - cx, yy - cy)
        down = np.degrees(np.abs(np.arctan2(xx - cx, yy - cy)))  # 0 = straight down
        sub = src_arr[y0:y1, x0:x1].astype(int)
        white = (sub.min(axis=2) > 120) & ((sub.max(axis=2) - sub.min(axis=2)) < 45)
        zone = (dist <= r) & (((down < 36) & (dist > cap_r + 3)) | ((down < 80) & (dist > dot_r + 3.5)))
        m = (zone & white).astype(np.uint8)
        m = cv2.dilate(m, np.ones((3, 3), np.uint8)) & zone.astype(np.uint8)
        blk = arr[y0:y1, x0:x1]
        blk[m > 0] = src_arr[y0:y1, x0:x1][m > 0]
    # ---- readouts
    for name, rect in READ.items():
        arr = clear_text(arr, rect)
    # ---- relabels: MIC GAIN -> PRE DRIVE, PRESET plaque -> CLIP
    arr = relabel(arr, (214, 187, 296, 211))
    arr = relabel(arr, (PLAQUE[0] + 3, PLAQUE[1] + 3, PLAQUE[2] - 3, PLAQUE[3] - 2), thr=110)
    # ---- fader: scale text and ticks off, slot area repainted later
    sx0, sy0, sx1, sy1 = SCALE_CLEAR
    m = np.zeros(arr.shape[:2], np.uint8)
    sub = arr[sy0:sy1, sx0:sx1].astype(int)
    m[sy0:sy1, sx0:sx1] = sub.max(axis=2) > 55
    arr = G.inpaint(arr, cv2.dilate(m, np.ones((5, 5), np.uint8)), 4)
    x0, y0, x1, y1 = SLOT
    m = np.zeros(arr.shape[:2], np.uint8)
    sub = arr[y0 - 10:y1 + 6, x0 - 10:x1 + 10].astype(int)
    m[y0 - 10:y1 + 6, x0 - 10:x1 + 10] = ((sub[..., 2] - sub[..., 0]) > 25) & (sub[..., 2] > 50)
    m[y0:y1 + 1, x0:x1 + 1] = 0
    arr = G.inpaint(arr, cv2.dilate(m, np.ones((3, 3), np.uint8)), 3)
    # ---- VU face
    arr = build_vu(arr)
    # ---- SIGNAL ORDER: the four slots become plain plate (the tiles are drawn live)
    holes = [(t[0] - TILE_PAD, t[1] - TILE_PAD + 2, t[2] + TILE_PAD, min(t[3] + TILE_PAD - 2, ORDER_BAND[3] - 1)) for t in TILES]
    arr = plain_rows(arr, ORDER_BAND, holes, rng)
    img = Image.fromarray(arr).convert("RGBA")
    # ---- put things back
    build_slot(img)
    print_scale(img)
    build_gr(img)
    print_vu(img)
    G.paste_center(img, G.condensed_text("PRE DRIVE", 20, (232, 235, 238), squeeze=0.84), 255, 199)
    G.paste_center(img, G.condensed_text("CLIP", 15, (226, 229, 233), squeeze=0.86), 1036, 836)
    d = ImageDraw.Draw(img)
    lx, ly = CLIP_LAMP
    d.ellipse((lx - 5.5, ly - 5.5, lx + 5.5, ly + 5.5), fill=(20, 8, 8, 255), outline=(60, 64, 72, 255))
    caps = {g: D.chrome_cap(cr) for g, (cr, dr) in CAP.items()}
    for name, (cx, cy), g in KNOBS:
        cap_r, dot_r = CAP[g]
        D.draw_well_and_dots(img, cx, cy, cap_r, dot_r)
        cap = caps[g]
        img.alpha_composite(cap, (int(round(cx - cap.size[0] / 2)), int(round(cy - cap.size[1] / 2))))
    return img


def tile_sprite(src, rect):
    x0, y0, x1, y1 = rect
    p = TILE_PAD
    crop = src.crop((x0 - p, y0 - p, x1 + p + 1, y1 + p + 1)).convert("RGBA")
    w, h = crop.size
    m = Image.new("L", (w, h), 0)
    ImageDraw.Draw(m).rounded_rectangle((3, 3, w - 4, h - 4), 8, fill=255)
    crop.putalpha(m.filter(ImageFilter.GaussianBlur(2.5)))
    return crop


def fader_cap(src):
    x0, y0, x1, y1 = CAP_SRC
    cap = G.to_np(src)[y0:y1, x0:x1].astype(np.float32)
    lum = cap.mean(axis=2, keepdims=True)
    cap = np.repeat(lum, 3, axis=2) * np.array([0.98, 1.0, 1.03])
    capi = Image.fromarray(np.clip(cap, 0, 255).astype(np.uint8)).convert("RGBA")
    w = x1 - x0
    capi = capi.resize((w, CAP_H), Image.LANCZOS)
    h = CAP_H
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
    capi.putalpha(m)
    out.alpha_composite(capi, (pad, pad))
    # a cyan index line across the middle of the cap
    dd = ImageDraw.Draw(out)
    dd.line((pad + 2, pad + h / 2, pad + w - 3, pad + h / 2), fill=(30, 230, 255, 255), width=2)
    return out, pad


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
    sprites = {}
    made = {}
    for name, (labels, rect, style) in BUTTONS.items():
        w, h = rect[2] - rect[0] + 1, rect[3] - rect[1] + 1
        lit_src, unlit_src = (LIT_T, UNLIT_T) if style == "t" else (LIT_S, UNLIT_S)
        longest = max(len(labels[0]), len(labels[1]))
        px = 17 if longest <= 3 else 16 if longest <= 5 else 14 if longest <= 6 else 13
        if labels[0] == "Ø":
            px = 24
        key = (labels, w, h, style)
        if key not in made:
            made[key] = make_switch2(src_arr, lit_src, unlit_src, (w, h), labels, px)
        frames, pad = made[key]
        fs = [scaled(f) for f in frames]
        fname = "btn_%s.png" % name.lower()
        A.vstrip(fs).save(os.path.join(OUT, fname), optimize=True)
        items.append(("Btn" + name, ed(rect[0] - pad), ed(rect[1] - pad), fs[0].size[0], fs[0].size[1]))
        sprites["Btn" + name] = (fs, ed(rect[0] - pad), ed(rect[1] - pad))
    G.MASTER = MASTER
    mframes, mpad = G.master_sprites(src)
    ms = [scaled(f) for f in mframes]
    A.vstrip(ms).save(os.path.join(OUT, "btn_master.png"), optimize=True)
    items.append(("BtnMaster", ed(MASTER[0] - mpad), ed(MASTER[1] - mpad), ms[0].size[0], ms[0].size[1]))

    # plate: switch glows removed around every button, then every switch printed in unlit
    arr = G.to_np(bg)
    m = np.zeros(arr.shape[:2], np.uint8)
    for name, (labels, rect, style) in list(BUTTONS.items()) + [("Master", (None, MASTER, None))]:
        bx0, by0, bx1, by1 = rect
        sub = arr[by0 - 12:by1 + 12, bx0 - 12:bx1 + 12].astype(int)
        m[by0 - 12:by1 + 12, bx0 - 12:bx1 + 12] |= (((sub[..., 2] - sub[..., 0]) > 30) & (sub[..., 1] > 60)).astype(np.uint8)
        m[by0 + 2:by1 - 1, bx0 + 2:bx1 - 1] = 0
    arr = G.inpaint(arr, cv2.dilate(m, np.ones((3, 3), np.uint8)), 4)
    bg = Image.fromarray(arr).convert("RGBA")
    bgs = bg.resize((W, H), Image.LANCZOS)
    for key, (fs, x, y) in sprites.items():
        bgs.alpha_composite(fs[0], (int(round(x)), int(round(y))))
    bgs.convert("RGB").save(os.path.join(OUT, "consolecore_bg.png"), optimize=True)

    # signal-order tiles
    for i, rect in enumerate(TILES):
        t = scaled(tile_sprite(src, rect))
        t.save(os.path.join(OUT, "tile_%d.png" % i), optimize=True)
        items.append(("Slot%d" % i, ed(rect[0] - TILE_PAD), ed(rect[1] - TILE_PAD), t.size[0], t.size[1]))
    items.append(("OrderBand", ed(ORDER_BAND[0]), ed(ORDER_BAND[1]), ed(ORDER_BAND[2] - ORDER_BAND[0]), ed(ORDER_BAND[3] - ORDER_BAND[1])))

    cap, cap_pad = fader_cap(src)
    caps = scaled(cap)
    caps.save(os.path.join(OUT, "fader_cap.png"), optimize=True)
    items.append(("Fader", ed(SLOT[0] - 6), ed(SLOT[1]), ed(SLOT[2] - SLOT[0] + 12), ed(SLOT[3] - SLOT[1])))
    items.append(("OutMeter", ed(SLOT[0] + 5), ed(SLOT[1] + 8), ed(6), ed(SLOT[3] - SLOT[1] - 16)))
    for i, r in enumerate(GR):
        items.append(("Gr%d" % i, ed(r[0]), ed(r[1]), ed(r[2] - r[0] + 1), ed(r[3] - r[1] + 1)))
    items.append(("Vu", ed(VU_FACE[0]), ed(VU_FACE[1]), ed(VU_FACE[2] - VU_FACE[0]), ed(VU_FACE[3] - VU_FACE[1])))
    items.append(("ClipLamp", ed(CLIP_LAMP[0] - 8), ed(CLIP_LAMP[1] - 8), ed(16), ed(16)))
    for name, (cx, cy), g in KNOBS:
        cap_r, dot_r = CAP[g]
        r = ed(dot_r + 2)
        items.append(("Knob" + name, ed(cx) - r, ed(cy) - r, 2 * r, 2 * r))
    for name, (x0, y0, x1, y1) in READ.items():
        items.append(("Read" + name, ed(x0 + 2), ed(y0 + 1), ed(x1 - x0 - 4), ed(y1 - y0 - 2)))
    for name, (x0, y0, x1, y1) in HOTSPOTS.items():
        items.append((name, ed(x0), ed(y0), ed(x1 - x0), ed(y1 - y0)))
    A.write_layout_header(LAYOUT, "hem::ccore::layout", items, (W, H))
    span = FADER_BOTTOM - FADER_TOP
    with open(LAYOUT, "a", newline="\n") as fh:
        fh.write("\nnamespace hem::ccore::layout {\n")
        fh.write("inline constexpr double kCapPad = %.3f;\n" % (cap_pad * S))
        fh.write("inline constexpr double kSlotCX = %.3f, kSlotTop = %.3f, kSlotBottom = %.3f;\n" % (ed(SLOT_CX), ed(SLOT[1] + 8), ed(SLOT[3] - 8)))
        fh.write("inline constexpr double kFaderYTop = %.3f, kFaderYBottom = %.3f; // cap centre at +18 and at the bottom\n" % (ed(FADER_TOP), ed(FADER_BOTTOM)))
        fh.write("inline constexpr double kFaderMarkBottomPos = %.3f; // must equal kFaderMarkBottom\n" % MARK_BOTTOM_POS)
        fh.write("inline constexpr double kFaderYMarkLow = %.3f;     // the -36 mark\n" % ed(FADER_BOTTOM - MARK_BOTTOM_POS * span))
        for i, marks in enumerate(GR_MARKS):
            fh.write("inline constexpr double kGrMarkY%d[5] = {%s}; // 0 -6 -12 -18 -24 dB\n" % (i, ", ".join("%.3f" % ed(y) for y in marks)))
        fh.write("inline constexpr double kVuPivotX = %.3f, kVuPivotY = %.3f, kVuRadius = %.3f, kVuSweepDeg = %.3f;\n"
                 % (ed(VU_PIVOT[0]), ed(VU_PIVOT[1]), ed(VU_R), VU_SWEEP))
        fh.write("inline constexpr double kClipLampX = %.3f, kClipLampY = %.3f, kClipLampR = %.3f;\n" % (ed(CLIP_LAMP[0]), ed(CLIP_LAMP[1]), ed(5.5)))
        fh.write("inline constexpr double kCap_big = %.3f, kDots_big = %.3f, kCap_cmp = %.3f, kDots_cmp = %.3f, kCap_sm = %.3f, kDots_sm = %.3f;\n"
                 % (ed(CAP["big"][0]), ed(CAP["big"][1]), ed(CAP["cmp"][0]), ed(CAP["cmp"][1]), ed(CAP["sm"][0]), ed(CAP["sm"][1])))
        fh.write("struct Pt { double x, y; };\n")
        for name, (cx, cy), g in KNOBS:
            fh.write("inline constexpr Pt kC%s{%.3f, %.3f};\n" % (name, ed(cx), ed(cy)))
        fh.write("} // namespace hem::ccore::layout\n")
    if preview:
        pv = bgs.copy()
        for name in ("BtnSplitOn", "BtnCompFastOn", "BtnGateFastOn", "BtnGate", "BtnDynEnable", "BtnLfShelf", "BtnHfShelf", "BtnCharA",
                     "BtnEqEnable", "BtnVuIn", "BtnClassic", "BtnRouteIns", "BtnScInt"):
            fs, x, y = sprites[name]
            pv.alpha_composite(fs[1], (int(round(x)), int(round(y))))
        pv.alpha_composite(ms[1], (int(round(ed(MASTER[0] - mpad))), int(round(ed(MASTER[1] - mpad)))))
        for i, rect in enumerate(TILES):
            pv.alpha_composite(scaled(tile_sprite(src, rect)), (int(round(ed(rect[0] - TILE_PAD))), int(round(ed(rect[1] - TILE_PAD)))))
        y = ed(FADER_TOP + (FADER_BOTTOM - MARK_BOTTOM_POS * span - FADER_TOP) * 3 / 8.0)
        pv.alpha_composite(caps, (int(round(ed(SLOT_CX) - caps.size[0] / 2)), int(round(y - caps.size[1] / 2 + 1.5))))
        pv.convert("RGB").save(preview)
    print("consolecore assets written:", W, "x", H)


if __name__ == "__main__":
    main()

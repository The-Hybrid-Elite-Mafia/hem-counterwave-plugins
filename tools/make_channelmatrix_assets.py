#!/usr/bin/env python3
# HEM ChannelMatrix - builds the editor resources from Steve's faceplate mockup.
# Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#
#   python3 tools/make_channelmatrix_assets.py [--preview out.png]
# Needs: Pillow, numpy, opencv-python-headless (build time only, never shipped).
# Input : art/mixing/channelmatrix_mockup.png (1672 x 941, the AI mockup with every control painted in)
# Output: plugins/channelmatrix/resource/*.png and plugins/channelmatrix/source/ChannelMatrixLayout.h
#
# What happens to the mockup (Steve: "remove the knobs, sliders, meters, cut them out, drop them back in"):
#   - all 40 knobs: painted caps, value arcs, pointers and dot scales removed; each comes back as a chrome cap in a black
#     well with a fresh dot scale. The editor draws the live glowing arc and pointer at the real value.
#   - every painted value (readout boxes, the preset name, the dropdowns' text, "No Processor Loaded") is cleared; the
#     editor prints the real values
#   - every switch (about 100) is rebuilt: unlit in the plate, lit / unlit sprites with fresh labels; the seven power
#     buttons get lit and dark sprites
#   - the module tab strip is rebuilt as six equal slots; the six module tabs become sprites the editor drags into any
#     order (the painted tabs had six different widths, so a tab could not move to another slot)
#   - INPUT / OUTPUT faders: caps, fills and the uneven painted scales removed; slots rebuilt, caps cut out once and
#     drawn live, the +18 .. -24 scales reprinted evenly (silence at the bottom of the travel)
#   - the output peak meter and both GR meters are emptied; the editor lights them from the real levels. The GR scales
#     (0, -6, -12, -24 unevenly, plus a stray mark) are reprinted 0 / -6 / -12 / -18 / -24 evenly
#   - the VU meter: the painted scale was wrong (-30 .. -3, then "0" twice, +1, +3) and the needle frozen; the face is
#     cleaned and a correct VU scale (-20 .. +3, red from 0) printed; the editor swings the needle with VU ballistics
#   - art fixes: the bottom-right "VU SOURCE" knob becomes "VU CAL" (the VU source is the IN / OUT / GR buttons);
#     "L <-> R" becomes "LINK" (it links this channel with the other ChannelMatrix channels of its GROUP, not left with
#     right); the INSERT MIX knob's "0:" scale end becomes "0"; the seven LINK SCOPE boxes are drawn live
import os
import sys

import cv2
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hem_art as A  # noqa: E402
import make_graphicforge_assets as G  # noqa: E402
import make_depthmatrix_assets as D  # noqa: E402
import make_consolecore_assets as C  # noqa: E402

SRC = os.path.join(A.ROOT, "art", "mixing", "channelmatrix_mockup.png")
OUT = os.path.join(A.ROOT, "plugins", "channelmatrix", "resource")
LAYOUT = os.path.join(A.ROOT, "plugins", "channelmatrix", "source", "ChannelMatrixLayout.h")
S = 0.75  # editor = mockup x 0.75 (1254 x 706)

# ---- knobs: centre measured on the mockup (cap edge fit), size class -> (cap radius, dot ring radius)
CAP = {"lg": (24.5, 35.0), "md": (21.5, 29.0), "sm": (19.5, 26.5)}
KNOBS = [
    ("SatAmount", (62.3, 357.8), "lg"), ("PreHp", (64.0, 503.5), "lg"), ("PreLp", (171.0, 506.0), "lg"), ("PreReso", (172.5, 640.3), "md"),
    ("LowFreq", (316.5, 324.3), "sm"), ("LowGain", (385.8, 324.3), "sm"), ("LowQ", (451.0, 325.0), "sm"),
    ("LmFreq", (316.8, 450.8), "sm"), ("LmGain", (385.8, 450.5), "sm"), ("LmQ", (451.0, 451.0), "sm"),
    ("HmFreq", (317.3, 577.8), "sm"), ("HmGain", (385.8, 577.5), "sm"), ("HmQ", (451.0, 578.0), "sm"),
    ("HiFreq", (316.5, 709.0), "sm"), ("HiGain", (386.0, 709.0), "sm"), ("HiQ", (451.5, 709.0), "sm"),
    ("B1Freq", (594.0, 374.0), "sm"), ("B1Thresh", (659.5, 374.5), "sm"), ("B1Out", (759.0, 494.0), "sm"),
    ("B2Freq", (594.5, 644.3), "sm"), ("B2Thresh", (659.8, 644.5), "sm"), ("B2Out", (759.5, 753.5), "sm"),
    ("CompThresh", (845.5, 376.0), "md"), ("CompRatio", (922.0, 376.0), "md"), ("CompAttack", (995.0, 376.3), "md"),
    ("CompRelease", (845.5, 507.3), "md"), ("CompMix", (922.5, 508.0), "md"), ("CompOut", (994.0, 507.0), "md"),
    ("CompScFreq", (848.0, 713.8), "sm"), ("CompScQ", (922.3, 714.3), "sm"),
    ("GateThresh", (1076.3, 370.8), "sm"), ("GateFloor", (1142.3, 369.8), "sm"), ("GateClose", (1210.3, 370.3), "sm"),
    ("GateAttack", (1089.5, 502.3), "md"), ("GateRelease", (1192.5, 502.0), "md"),
    ("GateHpFreq", (1090.5, 680.3), "md"), ("GateLpFreq", (1195.0, 681.0), "md"),
    ("InsMix", (1303.5, 570.0), "lg"), ("Width", (1597.0, 278.5), "lg"), ("VuCal", (1608.5, 807.0), "md"),
]
# knobs whose arc glows amber (the mockup's bipolar / threshold-style knobs); the rest glow cyan
AMBER_KNOBS = {"LowGain", "LmGain", "HmGain", "HiGain", "B1Thresh", "B2Thresh", "CompRatio", "CompMix", "GateFloor", "GateClose"}

# ---- value readout boxes (outer rect incl. the border; the text is cleared inside, the border stays)
READ = {
    "SatAmount": (30, 406, 99, 431), "PreHp": (29, 553, 101, 578), "PreLp": (134, 553, 209, 578), "PreReso": (146, 680, 207, 704),
    "LowFreq": (287, 364, 344, 388), "LowGain": (358, 364, 417, 388), "LowQ": (427, 364, 478, 388),
    "LmFreq": (287, 492, 344, 516), "LmGain": (358, 492, 418, 516), "LmQ": (427, 492, 479, 516),
    "HmFreq": (287, 618, 345, 643), "HmGain": (359, 618, 417, 643), "HmQ": (427, 618, 479, 643),
    "HiFreq": (287, 752, 345, 777), "HiGain": (359, 752, 417, 777), "HiQ": (427, 752, 479, 777),
    "B1Freq": (565, 419, 625, 445), "B1Thresh": (631, 420, 694, 445), "B1Out": (733, 521, 790, 545),
    "B2Freq": (564, 691, 627, 717), "B2Thresh": (632, 691, 696, 717), "B2Out": (733, 782, 790, 805),
    "CompThresh": (814, 420, 881, 446), "CompRatio": (891, 420, 956, 446), "CompAttack": (965, 420, 1030, 446),
    "CompRelease": (814, 551, 882, 577), "CompMix": (891, 552, 956, 577), "CompOut": (965, 552, 1031, 577),
    "CompScFreq": (819, 757, 883, 783), "CompScQ": (895, 757, 957, 783),
    "GateThresh": (1047, 415, 1109, 441), "GateFloor": (1114, 416, 1176, 441), "GateClose": (1181, 416, 1243, 441),
    "GateAttack": (1057, 548, 1126, 574), "GateRelease": (1159, 548, 1234, 574),
    "GateHpFreq": (1057, 722, 1127, 747), "GateLpFreq": (1163, 722, 1235, 748),
    "InsMix": (1275, 613, 1338, 638), "Width": (1566, 323, 1637, 348), "Input": (1462, 729, 1518, 752),
    "Output": (1596, 729, 1652, 752), "VuCal": (1574, 846, 1647, 871), "Preset": (1205, 48, 1309, 85),
}

# ---- switches: name -> (label, rect). The label is printed on both frames (cyan + glow when lit).
MODE_X = {"Pre": [(18, 59), (65, 105), (114, 153), (159, 188), (193, 216)],
          "Eq": [(239, 291), (300, 354), (370, 421), (431, 483), (492, 544)],
          "Dual": [(567, 609), (616, 658), (667, 707), (714, 754), (758, 793)],
          "Comp": [(812, 856), (863, 905), (918, 959), (966, 996), (1003, 1030)],
          "Gate": [(1050, 1089), (1095, 1136), (1143, 1181), (1186, 1213), (1219, 1241)],
          "Ins": [(1261, 1298), (1303, 1339), (1344, 1380), (1384, 1408), (1412, 1433)]}
BUTTONS = {}
for _m, _xs in MODE_X.items():
    for (_x0, _x1), (_n, _lab) in zip(_xs, (("Enable", "ENABLE"), ("Expand", "EXPAND"), ("Stereo", "STEREO"), ("DualMode", "DUAL"), ("Ms", "M/S"))):
        BUTTONS[_m + _n] = (_lab, (_x0, 229, _x1, 258))
BUTTONS.update({
    "SatOdd": ("ODD", (137, 322, 206, 343)), "SatEven": ("EVEN", (137, 350, 205, 373)), "SatDense": ("DENSE", (137, 377, 205, 400)),
    "SatExtreme": ("EXTREME", (137, 406, 205, 429)),
    "BumpOff": ("OFF", (27, 733, 86, 771)), "BumpP2": ("+2 dB", (90, 733, 149, 771)), "BumpP4": ("+4 dB", (154, 733, 212, 771)),
    "LowShelf": ("SHELF", (492, 302, 539, 326)), "LowBell": ("BELL", (492, 336, 539, 359)),
    "LmWide": ("WIDE", (492, 430, 539, 450)), "LmNarrow": ("NARROW", (492, 458, 540, 478)), "LmParam": ("PARAM", (492, 484, 540, 508)),
    "HmWide": ("WIDE", (492, 557, 539, 579)), "HmNarrow": ("NARROW", (492, 585, 540, 605)), "HmParam": ("PARAM", (492, 613, 540, 636)),
    "HiShelf": ("SHELF", (492, 689, 539, 711)), "HiBell": ("BELL", (492, 723, 540, 747)),
    "B1Comp": ("COMP", (636, 286, 681, 312)), "B1Expand": ("EXPAND", (691, 285, 737, 312)), "B1Limit": ("LIMIT", (746, 285, 786, 313)),
    "B2Comp": ("COMP", (636, 557, 681, 583)), "B2Expand": ("EXPAND", (691, 557, 737, 584)), "B2Limit": ("LIMIT", (746, 557, 786, 584)),
    "CharVca": ("VCA", (818, 277, 863, 306)), "CharFet": ("FET", (875, 277, 918, 306)), "CharOpt": ("OPT", (926, 277, 972, 306)),
    "CharSoft": ("SOFT", (979, 277, 1028, 306)),
    "ScLowShelf": ("LOW SHELF", (819, 623, 892, 658)), "ScBell": ("BELL", (898, 623, 955, 658)), "ScHp": ("HP", (966, 623, 1026, 658)),
    "GtGate": ("GATE", (1058, 275, 1142, 307)), "GtExpand": ("EXPAND", (1151, 275, 1234, 307)),
    "GateScHp": ("HP", (1137, 598, 1181, 623)), "GateScLp": ("LP", (1194, 598, 1237, 623)),
    "GateListen": ("LISTEN", (1057, 758, 1140, 793)), "GateLink": ("LINK", (1155, 758, 1239, 794)),
    "InsDryWet": ("DRY/WET", (1354, 531, 1433, 575)),
    "VuIn": ("IN", (1266, 758, 1318, 792)), "VuOut": ("OUT", (1324, 758, 1374, 792)), "VuGr": ("GR", (1383, 758, 1431, 792)),
    "MonStereo": ("STEREO", (1545, 385, 1598, 413)), "MonMono": ("MONO", (1604, 385, 1652, 413)),
    "MonL": ("L", (1547, 419, 1568, 443)), "MonR": ("R", (1574, 419, 1594, 443)), "MonM": ("M", (1603, 419, 1624, 443)),
    "MonS": ("S", (1630, 419, 1652, 443)),
    "Limiter": ("ON", (1544, 482, 1594, 517)), "Polarity": ("Ø", (1607, 482, 1653, 517)),
    "TabLink": ("CHANNEL LINK", (180, 817, 311, 845)), "TabCopy": ("COPY", (318, 817, 400, 845)),
    "TabExtSc": ("EXT SIDECHAIN", (405, 817, 520, 845)), "TabGuide": ("GUIDE", (529, 817, 608, 845)),
    "LinkOff": ("OFF", (46, 878, 96, 915)), "LinkOn": ("LINK", (108, 878, 176, 915)), "LinkGroup": ("", (187, 878, 255, 915)),
    "KeyHp": ("HP", (981, 887, 1022, 915)), "KeyLp": ("LP", (1029, 887, 1067, 915)),
    "FocusCurrent": ("CURRENT", (1088, 875, 1135, 916)), "FocusAll": ("ALL", (1141, 875, 1178, 916)),
})
# headphone LISTEN buttons: the art's own button (unlit) and a cyan-lit copy
ICON_BUTTONS = {"B1Listen": (698, 349, 741, 394), "B2Listen": (699, 618, 741, 664), "CompListen": (975, 705, 1020, 746),
                "InsListen": (1380, 681, 1427, 722)}
LIT_SRC, UNLIT_SRC = (370, 229, 421, 258), (431, 229, 483, 258)   # EQ STEREO (lit) and EQ DUAL (unlit)
POWERS = {"PrePower": (192, 188, 217, 212), "EqPower": (520, 187, 545, 212), "DualPower": (770, 187, 795, 212),
          "CompPower": (1002, 188, 1028, 213), "GatePower": (1216, 188, 1241, 213), "InsPower": (1407, 188, 1434, 213),
          "Master": (1608, 89, 1638, 118)}

# ---- dropdowns: (box, arrow left edge or None)
DROPS = {"Slope": ((22, 617, 126, 654), 100), "InsSelect": ((1266, 307, 1428, 340), 1404), "InsSc": ((1264, 684, 1360, 723), 1334),
         "CopyFrom": ((566, 888, 644, 914), 627), "CopyTo": ((653, 888, 710, 914), None), "KeySource": ((797, 888, 882, 914), 861),
         "KeyChannel": ((895, 888, 959, 914), 939)}
# ---- LINK SCOPE check boxes: (square, clickable area incl. the label)
CHECKS = {"ScopeAll": ((271, 874, 284, 887), (266, 868, 330, 892)), "ScopeEq": ((343, 874, 356, 887), (338, 868, 392, 892)),
          "ScopeDyn": ((404, 874, 416, 887), (399, 868, 460, 892)), "ExcludeSc": ((473, 874, 486, 887), (468, 866, 545, 912)),
          "ScopeGate": ((271, 899, 284, 912), (266, 894, 330, 918)), "ScopeComp": ((343, 899, 356, 912), (338, 894, 392, 918)),
          "ScopeInsert": ((404, 899, 416, 912), (399, 894, 465, 918))}
HOTSPOTS = {"HotPrev": (1184, 48, 1201, 85), "HotNext": (1313, 48, 1334, 85), "PresetName": (1205, 48, 1309, 85),
            "HotSave": (1344, 48, 1383, 85), "HotAB": (1393, 48, 1430, 85), "HotUndo": (1437, 48, 1474, 85),
            "HotRedo": (1480, 48, 1517, 85), "HotHelp": (1523, 48, 1562, 85), "HotTabLeft": (31, 141, 50, 168),
            "HotTabRight": (1621, 141, 1643, 168), "HotScan": (1266, 349, 1428, 383), "HotCopy": (719, 872, 774, 913),
            "HotPeakReset": (1459, 759, 1531, 798), "InsBox": (1264, 394, 1432, 506)}

# ---- module tab strip: six equal slots (the seventh painted slot stays an empty plate slot)
STRIP = (56, 140, 1466, 170)
SLOT_GAP = 10
N_SLOTS = 6
MOD_RGB = [(0, 190, 255), (255, 196, 0), (0, 225, 140), (255, 48, 48), (40, 140, 255), (190, 60, 255)]

# ---- faders (INPUT, OUTPUT): slot, cap travel and scale
FADERS = {"Input": {"slot": (1472, 556, 1497, 724), "cx": 1484.5, "labels_x": 1512, "align": "l", "clear": [(1458, 540, 1550, 727)]},
          "Output": {"slot": (1615, 556, 1640, 724), "cx": 1627.5, "labels_x": 1600, "align": "r", "clear": [(1565, 540, 1655, 727)]}}
FADER_TOP, FADER_BOTTOM = 563.0, 715.0          # cap centre at +18 and at the bottom (silence)
MARK_BOTTOM_POS = 0.06                          # position of the -24 mark (ChannelMatrixParams.h kFaderMarkBottom)
MARKS = ["+18", "+12", "+6", "0", "-6", "-12", "-18", "-24"]
CAP_SRC = (1471, 597, 1497, 641)
CAP_H = 30
TITLES_KEEP = [(1462, 537, 1500, 557), (1604, 537, 1652, 557)]   # the INPUT / OUTPUT titles stay

# ---- output peak meter (two columns) and the GR meters
OUT_METER = (1452, 253, 1497, 510)
OUT_COLS = [(1458, 1471), (1478, 1491)]
OUT_TOP_Y, OUT_BOTTOM_Y = 261.0, 501.0           # printed +18 (= 0 dBFS) and -24 (= -42 dBFS)
GR = [(749, 343, 772, 445), (749, 612, 772, 714)]
GR_LABEL_CLEAR = [(773, 343, 800, 448), (773, 612, 800, 717)]

# ---- VU
VU_FACE = (1215, 825, 1530, 917)
VU_SCREWS = [(1222, 901), (1520, 901)]
VU_PIVOT = (1372.0, 1290.0)
VU_R = 420.0
VU_SWEEP = 18.0
VU_MARKS = [-20, -10, -7, -5, -3, -2, -1, 0, 1, 2, 3]

INS_BOX = (1264, 394, 1432, 506)
KNOB_C = {n: c for n, c, g in KNOBS}
Q_LABELS = ["LowQ", "LmQ", "HmQ", "HiQ", "CompScQ"]
RELABEL_VUCAL = (1572, 762, 1650, 781)


def vu_angle(db):
    lo, hi = 10 ** (-20 / 20.0), 10 ** (3 / 20.0)
    f = (10 ** (max(-20.0, min(3.0, db)) / 20.0) - lo) / (hi - lo)
    return -VU_SWEEP + 2 * VU_SWEEP * f


def build_vu(arr):
    C.VU_FACE, C.VU_SCREWS = VU_FACE, VU_SCREWS
    return C.build_vu(arr)


def print_vu(img):
    C.VU_FACE, C.VU_PIVOT, C.VU_R, C.VU_SWEEP, C.VU_MARKS = VU_FACE, VU_PIVOT, VU_R, VU_SWEEP, VU_MARKS
    # the ConsoleCore printer, then the face's "VU" moved to this meter's centre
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
        d.line([pt(a, r) for a in np.linspace(d0, d1, 120)], fill=col, width=int(wid * ss))
    a0, a1, az = vu_angle(-20), vu_angle(3), vu_angle(0)
    arc(a0, az, VU_R, ink, 1.6)
    for r in np.arange(VU_R, VU_R + 5.5, 0.5):
        arc(az, a1, r, red, 1.0)
    for db in VU_MARKS:
        a = vu_angle(db)
        d.line([pt(a, VU_R), pt(a, VU_R + 9)], fill=red if db > 0 else ink, width=int(1.8 * ss))
    for db in (-15, -4):
        a = vu_angle(db)
        d.line([pt(a, VU_R), pt(a, VU_R + 5)], fill=ink, width=int(1.2 * ss))
    img.alpha_composite(lay.resize((w, h), Image.LANCZOS), (x0, y0))
    for db in VU_MARKS:
        a = vu_angle(db)
        lx, ly = VU_PIVOT[0] + np.sin(np.radians(a)) * (VU_R + 20), VU_PIVOT[1] - np.cos(np.radians(a)) * (VU_R + 20)
        lab = ("+%d" % db) if db > 0 else ("%d" % abs(db))
        G.paste_center(img, G.condensed_text(lab, 14, (200, 22, 18) if db > 0 else (30, 26, 22), squeeze=0.84), lx, ly)
    G.paste_center(img, G.condensed_text("–", 16, (30, 26, 22)), x0 + 30, y0 + 20)
    G.paste_center(img, G.condensed_text("+", 16, (200, 22, 18)), x1 - 30, y0 + 20)
    G.paste_center(img, G.condensed_text("VU", 30, (30, 26, 22), squeeze=0.9), VU_PIVOT[0], 892)


def fill_plain(arr, rect, rng, grain=1.2):
    """Replaces a rectangle with the plate around it: each row runs from the plate left of it to the plate right of it."""
    x0, y0, x1, y1 = rect
    lum = arr.astype(np.float32).mean(axis=2)
    for y in range(y0, y1 + 1):
        def side(xs):
            xs = [x for x in xs if 0 <= x < arr.shape[1]]
            px = arr[y, xs].astype(np.float32)
            lv = lum[y, xs]
            ok = lv <= np.percentile(lv, 50) + 1
            return np.median(px[ok], axis=0)
        left, right = side(range(x0 - 6, x0 - 1)), side(range(x1 + 2, x1 + 7))
        n = x1 - x0 + 1
        t = np.linspace(0, 1, n)[:, None]
        arr[y, x0:x1 + 1] = np.clip(left * (1 - t) + right * t + rng.normal(0, grain, (n, 1)), 0, 255)
    return arr


def box_interior(arr, rect, inset, rng):
    """Clears the inside of a framed box to the box's own (darkest-half) colour, keeping its frame."""
    x0, y0, x1, y1 = rect
    sub = arr[y0 + inset:y1 - inset + 1, x0 + inset:x1 - inset + 1].astype(np.float32)
    lum = sub.mean(axis=2)
    base = np.median(sub[lum <= np.percentile(lum, 50)], axis=0)
    h, w = sub.shape[:2]
    yy = np.linspace(-1, 1, h)[:, None, None]
    shade = 1.0 - 0.06 * yy  # a touch lighter at the top, like the plate's boxes
    arr[y0 + inset:y1 - inset + 1, x0 + inset:x1 - inset + 1] = np.clip(base * shade + rng.normal(0, 1.0, (h, w, 1)), 0, 255)
    return arr


def icon_frames(src_arr, rect, pad=10):
    """The art's own headphone button (unlit) and a lit copy: white ink turned cyan with a glow."""
    x0, y0, x1, y1 = rect
    crop = src_arr[y0:y1 + 1, x0:x1 + 1].astype(np.float32)
    h, w = crop.shape[:2]
    lum = crop.max(axis=2)
    ink = np.clip((lum - 110) / 90.0, 0, 1)
    inner = np.zeros((h, w), np.float32)
    inner[5:h - 5, 5:w - 5] = 1
    ink *= inner
    unlit = crop.copy()
    lit = crop * (1 - ink[..., None]) + np.array([40, 245, 255], np.float32) * ink[..., None]
    frames = []
    for k, body in enumerate((unlit, lit)):
        f = Image.new("RGBA", (w + 2 * pad, h + 2 * pad), (0, 0, 0, 0))
        if k == 1:
            halo = Image.new("L", f.size, 0)
            ImageDraw.Draw(halo).rounded_rectangle((pad - 1, pad - 1, pad + w, pad + h), 7, fill=200)
            hl = Image.new("RGBA", f.size, (0, 220, 255, 0))
            hl.putalpha(halo.filter(ImageFilter.GaussianBlur(5)).point(lambda v: v * 3 // 5))
            f.alpha_composite(hl)
        bi = Image.fromarray(np.clip(body, 0, 255).astype(np.uint8)).convert("RGBA")
        m = Image.new("L", (w, h), 0)
        ImageDraw.Draw(m).rounded_rectangle((0, 0, w - 1, h - 1), 5, fill=255)
        bi.putalpha(m)
        f.alpha_composite(bi, (pad, pad))
        frames.append(f)
    return frames, pad


def power_frames(src, rect):
    G.MASTER = rect
    return G.master_sprites(src)


def tab_tile(w, h, rgb, ss=4):
    """A module tab: dark glass with the module's colour as a glowing rim and a grip, like the painted tabs."""
    pad = 8
    W, H = (w + 2 * pad) * ss, (h + 2 * pad) * ss
    lay = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    glow = Image.new("L", (W, H), 0)
    ImageDraw.Draw(glow).rounded_rectangle((pad * ss, pad * ss, (pad + w) * ss, (pad + h) * ss), 5 * ss, outline=255, width=3 * ss)
    glow = glow.filter(ImageFilter.GaussianBlur(4 * ss))
    gl = Image.new("RGBA", (W, H), rgb + (0,))
    gl.putalpha(glow.point(lambda v: v * 2 // 3))
    lay.alpha_composite(gl)
    d = ImageDraw.Draw(lay)
    x0, y0, x1, y1 = pad * ss, pad * ss, (pad + w) * ss, (pad + h) * ss
    d.rounded_rectangle((x0, y0, x1, y1), 5 * ss, fill=(10, 14, 20, 255))
    for k in range(h * ss):  # glassy vertical shade, tinted
        t = k / (h * ss)
        c = tuple(int(10 + 16 * (1 - t) + v * 0.10 * (1 - abs(t - 0.35))) for v in rgb)
        d.line((x0 + 2 * ss, y0 + k, x1 - 2 * ss, y0 + k), fill=c + (255,))
    m = Image.new("L", (W, H), 0)
    ImageDraw.Draw(m).rounded_rectangle((x0, y0, x1, y1), 5 * ss, fill=255)
    body = lay.copy()
    lay = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    lay.alpha_composite(gl)
    body.putalpha(m)
    lay.alpha_composite(body)
    d = ImageDraw.Draw(lay)
    d.rounded_rectangle((x0, y0, x1, y1), 5 * ss, outline=rgb + (255,), width=int(1.6 * ss))
    for r in range(3):  # grip dots
        for c in range(2):
            cx, cy = x0 + (14 + c * 6) * ss, y0 + (h / 2 - 6 + r * 6) * ss
            d.ellipse((cx - 1.4 * ss, cy - 1.4 * ss, cx + 1.4 * ss, cy + 1.4 * ss), fill=(200, 210, 220, 230))
    return lay.resize((w + 2 * pad, h + 2 * pad), Image.LANCZOS), pad


def slot_rects():
    x0, y0, x1, y1 = STRIP
    w = (x1 - x0 - (N_SLOTS - 1) * SLOT_GAP) / N_SLOTS
    return [(x0 + i * (w + SLOT_GAP), y0, x0 + i * (w + SLOT_GAP) + w, y1) for i in range(N_SLOTS)]


def build_strip(img):
    """The order strip's six empty slots (dark recessed glass) where the tabs sit."""
    d = ImageDraw.Draw(img)
    for x0, y0, x1, y1 in slot_rects():
        d.rounded_rectangle((x0, y0, x1, y1), 5, fill=(9, 11, 14, 255), outline=(36, 41, 50, 255), width=1)


def build_slot(img, f):
    x0, y0, x1, y1 = f["slot"]
    cx = f["cx"]
    d = ImageDraw.Draw(img)
    d.rounded_rectangle((x0, y0, x1, y1), 5, fill=(9, 10, 12, 255), outline=(42, 48, 60, 255), width=2)
    d.rounded_rectangle((x0 + 3, y0 + 3, x1 - 3, y1 - 3), 4, fill=(6, 7, 9, 255))
    d.rectangle((cx - 4, y0 + 7, cx + 4, y1 - 7), fill=(11, 12, 15, 255))
    d.line((cx, y0 + 9, cx, y1 - 9), fill=(24, 27, 32, 255), width=1)


def print_fader_scale(img, f):
    d = ImageDraw.Draw(img)
    span = FADER_BOTTOM - FADER_TOP
    y_top, y_bot = FADER_TOP, FADER_BOTTOM - MARK_BOTTOM_POS * span
    x0, _, x1, _ = f["slot"]
    for k, lab in enumerate(MARKS):
        y = y_top + (y_bot - y_top) * k / (len(MARKS) - 1)
        if f["align"] == "l":
            d.line((x1 + 3, y, x1 + 10, y), fill=(200, 204, 210, 255), width=2)
            t = G.condensed_text(lab, 15, (232, 235, 238), squeeze=0.84)
            img.alpha_composite(t, (int(f["labels_x"]), int(round(y - t.size[1] / 2))))
        else:
            d.line((x0 - 10, y, x0 - 3, y), fill=(200, 204, 210, 255), width=2)
            t = G.condensed_text(lab, 15, (232, 235, 238), squeeze=0.84)
            img.alpha_composite(t, (int(f["labels_x"] - t.size[0]), int(round(y - t.size[1] / 2))))
        if k < len(MARKS) - 1:
            for j in (1, 2):
                yy = y + (y_bot - y_top) / (len(MARKS) - 1) * j / 3.0
                if f["align"] == "l":
                    d.line((x1 + 3, yy, x1 + 7, yy), fill=(110, 114, 120, 255), width=1)
                else:
                    d.line((x0 - 7, yy, x0 - 3, yy), fill=(110, 114, 120, 255), width=1)


def build_meters(img):
    d = ImageDraw.Draw(img)
    x0, y0, x1, y1 = OUT_METER
    d.rectangle((x0, y0, x1, y1), fill=(8, 9, 11, 255), outline=(40, 45, 54, 255))
    for cx0, cx1 in OUT_COLS:
        d.rectangle((cx0, y0 + 3, cx1, y1 - 3), fill=(12, 13, 16, 255))
        n = 24
        for k in range(n):
            sy0 = OUT_TOP_Y + k * (OUT_BOTTOM_Y - OUT_TOP_Y + 6) / n - 3
            d.rectangle((cx0 + 1, sy0, cx1 - 1, sy0 + (OUT_BOTTOM_Y - OUT_TOP_Y + 6) / n - 2), fill=(18, 20, 24, 255))
    for (gx0, gy0, gx1, gy1), (lx0, ly0, lx1, ly1) in zip(GR, GR_LABEL_CLEAR):
        d.rectangle((gx0, gy0, gx1, gy1), fill=(8, 9, 11, 255), outline=(40, 45, 54, 255))
        for k in range(12):
            sy0 = gy0 + 4 + k * (gy1 - gy0 - 7) / 12.0
            d.rectangle((gx0 + 4, sy0, gx1 - 4, sy0 + (gy1 - gy0 - 7) / 12.0 - 2), fill=(18, 20, 24, 255))
        for k, lab in enumerate(("0", "-6", "-12", "-18", "-24")):
            y = gr_mark_y((gx0, gy0, gx1, gy1), k)
            d.line((gx1 + 2, y, gx1 + 7, y), fill=(200, 204, 210, 255), width=2)
            t = G.condensed_text(lab, 14, (232, 235, 238), squeeze=0.84)
            img.alpha_composite(t, (gx1 + 9, int(round(y - t.size[1] / 2))))


def gr_mark_y(rect, k):
    gx0, gy0, gx1, gy1 = rect
    return gy0 + 6 + (gy1 - gy0 - 12) * k / 4.0


def build_background(src):
    rng = np.random.default_rng(23)
    src_arr = G.to_np(src)
    arr = src_arr.copy()
    # ---- knobs out
    for _ in range(2):
        for name, (cx, cy), g in KNOBS:
            arr = D.disc_fill(arr, cx, cy, CAP[g][1] + 5.0, rng)
    for name, (cx, cy), g in KNOBS:
        arr = D.smooth_disc(arr, cx, cy, CAP[g][1] + 5.0)
    # the scale-end numbers sit inside the erased disc, in the dot ring's gap at the bottom: put them back (white print
    # only, never the coloured arc glow); INSERT MIX's "0:" is reprinted below instead
    for name, (cx, cy), g in KNOBS:
        if name in ("InsMix", "B2Thresh"):
            continue
        cap_r, dot_r = CAP[g]
        r = dot_r + 5.0
        y0, y1, x0, x1 = int(cy), int(cy + r + 2), int(cx - r - 2), int(cx + r + 3)
        yy, xx = np.mgrid[y0:y1, x0:x1]
        dist = np.hypot(xx - cx, yy - cy)
        down = np.degrees(np.abs(np.arctan2(xx - cx, yy - cy)))
        sub = src_arr[y0:y1, x0:x1].astype(int)
        white = (sub.min(axis=2) > 120) & ((sub.max(axis=2) - sub.min(axis=2)) < 45)
        zone = (dist <= r) & (((down < 36) & (dist > cap_r + 3)) | ((down < 80) & (dist > dot_r + 3.5)))
        m = (zone & white).astype(np.uint8)
        m = cv2.dilate(m, np.ones((3, 3), np.uint8)) & zone.astype(np.uint8)
        blk = arr[y0:y1, x0:x1]
        blk[m > 0] = src_arr[y0:y1, x0:x1][m > 0]
    # the label above each knob (FREQ, THRESHOLD ...) reaches into the erased disc: its white print outside the dot ring
    # comes back the same way
    for name, (cx, cy), g in KNOBS:
        cap_r, dot_r = CAP[g]
        r = dot_r + 5.0
        y0, y1, x0, x1 = int(cy - r - 2), int(cy), int(cx - r - 2), int(cx + r + 3)
        yy, xx = np.mgrid[y0:y1, x0:x1]
        dist = np.hypot(xx - cx, yy - cy)
        up = np.degrees(np.abs(np.arctan2(xx - cx, cy - yy)))
        sub = src_arr[y0:y1, x0:x1].astype(int)
        white = (sub.min(axis=2) > 120) & ((sub.max(axis=2) - sub.min(axis=2)) < 45)
        zone = (dist <= r) & (dist > dot_r + 3.0) & (up < 60)
        m = (zone & white).astype(np.uint8)
        m = cv2.dilate(m, np.ones((3, 3), np.uint8)) & zone.astype(np.uint8)
        blk = arr[y0:y1, x0:x1]
        blk[m > 0] = src_arr[y0:y1, x0:x1][m > 0]
    # ---- readouts, dropdown text, the INSERT box, relabels
    for name, rect in READ.items():
        arr = C.clear_text(arr, rect)
    for name, ((x0, y0, x1, y1), ax) in DROPS.items():
        arr = C.clear_text(arr, (x0, y0, (ax - 1) if ax else x1, y1), inset=3)
    arr = box_interior(arr, INS_BOX, 4, rng)
    arr = C.relabel(arr, RELABEL_VUCAL)
    arr = C.relabel(arr, (1268, 597, 1290, 612), thr=110)                 # INSERT MIX "0:"
    for name in ("B1Out", "B2Out"):  # OUTPUT sits close over these two knobs: printed fresh
        cx, cy = KNOB_C[name]
        arr = C.relabel(arr, (int(cx - 30), int(cy - 43), int(cx + 30), int(cy - 23)), thr=110)
    cx, cy = KNOB_C["B2Thresh"]
    arr = C.relabel(arr, (int(cx - 34), int(cy + 24), int(cx + 34), int(cy + 42)), thr=110)  # BAND 2 THRESH "-20  0"
    for name in Q_LABELS:
        cx, cy = KNOB_C[name]
        arr = C.relabel(arr, (int(cx - 11), int(cy - 47), int(cx + 11), int(cy - 27)), thr=110)
    for (sq, area) in CHECKS.values():
        x0, y0, x1, y1 = sq
        arr = fill_plain(arr, (x0 - 3, y0 - 3, x1 + 3, y1 + 3), rng)
    # ---- faders, meters, VU, order strip
    for f in FADERS.values():
        for rect in f["clear"]:
            x0, y0, x1, y1 = rect
            keep = arr.copy()
            arr = fill_plain(arr, rect, rng)
            for kx0, ky0, kx1, ky1 in TITLES_KEEP:
                arr[ky0:ky1 + 1, kx0:kx1 + 1] = keep[ky0:ky1 + 1, kx0:kx1 + 1]
    for rect in [OUT_METER] + GR + GR_LABEL_CLEAR:
        x0, y0, x1, y1 = rect
        arr = fill_plain(arr, (x0 - 3, y0 - 3, x1 + 3, y1 + 3), rng)
    arr = build_vu(arr)
    sx0, sy0, sx1, sy1 = STRIP
    arr = fill_plain(arr, (sx0 - 2, sy0 - 2, sx1 + 2, sy1 + 2), rng)
    img = Image.fromarray(arr).convert("RGBA")
    # ---- put things back
    build_strip(img)
    for f in FADERS.values():
        build_slot(img, f)
        print_fader_scale(img, f)
    build_meters(img)
    print_vu(img)
    G.paste_center(img, G.condensed_text("VU CAL", 17, (232, 235, 238), squeeze=0.84), (RELABEL_VUCAL[0] + RELABEL_VUCAL[2]) / 2,
                   (RELABEL_VUCAL[1] + RELABEL_VUCAL[3]) / 2)
    G.paste_center(img, G.condensed_text("0", 15, (232, 235, 238), squeeze=0.84), 1278, 605)
    for name in Q_LABELS:  # the "Q" over each Q knob lost its tail to the erased dot ring: printed fresh
        cx, cy = KNOB_C[name]
        G.paste_center(img, G.condensed_text("Q", 16, (232, 235, 238), squeeze=0.9), cx, cy - 37)
    for name in ("B1Out", "B2Out"):
        cx, cy = KNOB_C[name]
        G.paste_center(img, G.condensed_text("OUTPUT", 17, (232, 235, 238), squeeze=0.84), cx, cy - 35)
    # BAND 2 THRESH: the mockup printed -20 .. 0, the knob runs -60 .. 0 like BAND 1
    cx, cy = KNOB_C["B2Thresh"]
    G.paste_center(img, G.condensed_text("-60", 15, (232, 235, 238), squeeze=0.84), cx - 20, cy + 33)
    G.paste_center(img, G.condensed_text("0", 15, (232, 235, 238), squeeze=0.84), cx + 21, cy + 33)
    d = ImageDraw.Draw(img)
    for (sq, area) in CHECKS.values():
        x0, y0, x1, y1 = sq
        d.rounded_rectangle((x0, y0, x1, y1), 2, fill=(8, 9, 11, 255), outline=(120, 126, 136, 255), width=1)
    caps = {g: D.chrome_cap(cr) for g, (cr, dr) in CAP.items()}
    for name, (cx, cy), g in KNOBS:
        cap_r, dot_r = CAP[g]
        D.draw_well_and_dots(img, cx, cy, cap_r, dot_r)
        cap = caps[g]
        img.alpha_composite(cap, (int(round(cx - cap.size[0] / 2)), int(round(cy - cap.size[1] / 2))))
    return img


def fader_cap(src):
    x0, y0, x1, y1 = CAP_SRC
    cap = G.to_np(src)[y0:y1, x0:x1].astype(np.float32)
    lum = cap.mean(axis=2, keepdims=True)
    cap = np.repeat(lum, 3, axis=2) * np.array([0.98, 1.0, 1.03])
    capi = Image.fromarray(np.clip(cap, 0, 255).astype(np.uint8)).convert("RGBA")
    w = x1 - x0
    capi = capi.resize((w, CAP_H), Image.LANCZOS)
    h, pad = CAP_H, 6
    out = Image.new("RGBA", (w + 2 * pad, h + 2 * pad + 4), (0, 0, 0, 0))
    m = Image.new("L", (w, h), 0)
    ImageDraw.Draw(m).rounded_rectangle((0, 0, w - 1, h - 1), 3, fill=255)
    sh = Image.new("L", out.size, 0)
    sh.paste(m, (pad, pad + 4))
    shadow = Image.new("RGBA", out.size, (0, 0, 0, 0))
    shadow.putalpha(sh.filter(ImageFilter.GaussianBlur(3.5)).point(lambda v: v * 7 // 10))
    out.alpha_composite(shadow)
    capi.putalpha(m)
    out.alpha_composite(capi, (pad, pad))
    ImageDraw.Draw(out).line((pad + 2, pad + h / 2, pad + w - 3, pad + h / 2), fill=(30, 230, 255, 255), width=2)
    return out, pad


def scaled(img, f=S):
    return img.resize((max(1, round(img.size[0] * f)), max(1, round(img.size[1] * f))), Image.LANCZOS)


def ed(v):
    return v * S


def main():
    preview = sys.argv[sys.argv.index("--preview") + 1] if "--preview" in sys.argv else None
    os.makedirs(OUT, exist_ok=True)
    for old in os.listdir(OUT):
        if old.endswith(".png"):
            os.remove(os.path.join(OUT, old))
    src = Image.open(SRC).convert("RGBA")
    src_arr = G.to_np(src)
    W, H = round(src.size[0] * S), round(src.size[1] * S)
    bg = build_background(src)
    items, sprites, made = [], {}, {}
    for name, (label, rect) in BUTTONS.items():
        w, h = rect[2] - rect[0] + 1, rect[3] - rect[1] + 1
        n = len(label)
        px = 16 if n <= 3 else 15 if n <= 5 else 14 if n <= 7 else 13
        if h < 26:
            px -= 2
        if label == "Ø":
            px = 22
        while px > 9 and label and G.condensed_text(label, px, (255, 255, 255)).size[0] - 10 > w - 8:
            px -= 1  # fit the label inside its button (the narrow mode buttons)
        key = (label, w, h)
        if key not in made:
            made[key] = C.make_switch2(src_arr, LIT_SRC, UNLIT_SRC, (w, h), (label, label), px)
        frames, pad = made[key]
        fs = [scaled(f) for f in frames]
        fname = "btn_%s.png" % name.lower()
        A.vstrip(fs).save(os.path.join(OUT, fname), optimize=True)
        items.append(("Btn" + name, ed(rect[0] - pad), ed(rect[1] - pad), fs[0].size[0], fs[0].size[1]))
        sprites["Btn" + name] = (fs, ed(rect[0] - pad), ed(rect[1] - pad))
    for name, rect in ICON_BUTTONS.items():
        frames, pad = icon_frames(src_arr, rect)
        fs = [scaled(f) for f in frames]
        A.vstrip(fs).save(os.path.join(OUT, "btn_%s.png" % name.lower()), optimize=True)
        items.append(("Btn" + name, ed(rect[0] - pad), ed(rect[1] - pad), fs[0].size[0], fs[0].size[1]))
        sprites["Btn" + name] = (fs, ed(rect[0] - pad), ed(rect[1] - pad))
    for name, rect in POWERS.items():
        frames, pad = power_frames(src, rect)
        fs = [scaled(f) for f in frames]
        A.vstrip(fs).save(os.path.join(OUT, "btn_%s.png" % name.lower()), optimize=True)
        items.append(("Btn" + name, ed(rect[0] - pad), ed(rect[1] - pad), fs[0].size[0], fs[0].size[1]))
        sprites["Btn" + name] = (fs, ed(rect[0] - pad), ed(rect[1] - pad))

    # plate: glows around every switch removed, then every switch printed unlit
    arr = G.to_np(bg)
    m = np.zeros(arr.shape[:2], np.uint8)
    all_rects = [r for (_, r) in BUTTONS.values()] + list(ICON_BUTTONS.values()) + list(POWERS.values())
    for bx0, by0, bx1, by1 in all_rects:
        sub = arr[by0 - 12:by1 + 12, bx0 - 12:bx1 + 12].astype(int)
        cyan = ((sub[..., 2] - sub[..., 0]) > 30) & (sub[..., 1] > 60)
        m[by0 - 12:by1 + 12, bx0 - 12:bx1 + 12] |= cyan.astype(np.uint8)
        m[by0 + 2:by1 - 1, bx0 + 2:bx1 - 1] = 0
    arr = G.inpaint(arr, cv2.dilate(m, np.ones((3, 3), np.uint8)), 4)
    bg = Image.fromarray(arr).convert("RGBA")
    bgs = bg.resize((W, H), Image.LANCZOS)
    for key, (fs, x, y) in sprites.items():
        bgs.alpha_composite(fs[0], (int(round(x)), int(round(y))))
    bgs.convert("RGB").save(os.path.join(OUT, "channelmatrix_bg.png"), optimize=True)

    # module tabs (one per module, same size) and the six slots
    slots = slot_rects()
    sw, sh = int(round(slots[0][2] - slots[0][0])), int(round(slots[0][3] - slots[0][1]))
    tile_pad = 8
    for i, rgb in enumerate(MOD_RGB):
        t, tile_pad = tab_tile(sw, sh, rgb)
        scaled(t).save(os.path.join(OUT, "tab_%d.png" % i), optimize=True)
    for i, (x0, y0, x1, y1) in enumerate(slots):
        items.append(("Slot%d" % i, ed(x0), ed(y0), ed(x1 - x0), ed(y1 - y0)))
    items.append(("OrderBand", ed(STRIP[0]), ed(STRIP[1] - 4), ed(STRIP[2] - STRIP[0]), ed(STRIP[3] - STRIP[1] + 8)))

    cap, cap_pad = fader_cap(src)
    caps = scaled(cap)
    caps.save(os.path.join(OUT, "fader_cap.png"), optimize=True)
    for name, f in FADERS.items():
        x0, y0, x1, y1 = f["slot"]
        items.append(("Fader" + name, ed(x0 - 8), ed(y0), ed(x1 - x0 + 16), ed(y1 - y0)))
    items.append(("OutMeter", ed(OUT_METER[0]), ed(OUT_METER[1]), ed(OUT_METER[2] - OUT_METER[0] + 1), ed(OUT_METER[3] - OUT_METER[1] + 1)))
    for i, r in enumerate(GR):
        items.append(("Gr%d" % i, ed(r[0]), ed(r[1]), ed(r[2] - r[0] + 1), ed(r[3] - r[1] + 1)))
    items.append(("Vu", ed(VU_FACE[0]), ed(VU_FACE[1]), ed(VU_FACE[2] - VU_FACE[0]), ed(VU_FACE[3] - VU_FACE[1])))
    for name, (cx, cy), g in KNOBS:
        r = ed(CAP[g][1] + 2)
        items.append(("Knob" + name, ed(cx) - r, ed(cy) - r, 2 * r, 2 * r))
    for name, (x0, y0, x1, y1) in READ.items():
        items.append(("Read" + name, ed(x0 + 2), ed(y0 + 1), ed(x1 - x0 - 4), ed(y1 - y0 - 2)))
    for name, ((x0, y0, x1, y1), ax) in DROPS.items():
        items.append(("Drop" + name, ed(x0), ed(y0), ed(x1 - x0 + 1), ed(y1 - y0 + 1)))
        items.append(("DropText" + name, ed(x0 + 4), ed(y0 + 2), ed(((ax - 2) if ax else x1 - 3) - x0 - 4), ed(y1 - y0 - 3)))
    for name, (sq, area) in CHECKS.items():
        items.append(("Check" + name, ed(area[0]), ed(area[1]), ed(area[2] - area[0]), ed(area[3] - area[1])))
        items.append(("Box" + name, ed(sq[0]), ed(sq[1]), ed(sq[2] - sq[0] + 1), ed(sq[3] - sq[1] + 1)))
    for name, (x0, y0, x1, y1) in HOTSPOTS.items():
        items.append((name, ed(x0), ed(y0), ed(x1 - x0), ed(y1 - y0)))
    A.write_layout_header(LAYOUT, "hem::cmatrix::layout", items, (W, H))
    span = FADER_BOTTOM - FADER_TOP
    with open(LAYOUT, "a", newline="\n") as fh:
        fh.write("\nnamespace hem::cmatrix::layout {\n")
        fh.write("inline constexpr double kCapPad = %.3f, kTabPad = %.3f;\n" % (cap_pad * S, tile_pad * S))
        for name, f in FADERS.items():
            fh.write("inline constexpr double kSlotCX%s = %.3f;\n" % (name, ed(f["cx"])))
        fh.write("inline constexpr double kSlotTop = %.3f, kSlotBottom = %.3f;\n" % (ed(FADERS["Input"]["slot"][1] + 7), ed(FADERS["Input"]["slot"][3] - 7)))
        fh.write("inline constexpr double kFaderYTop = %.3f, kFaderYBottom = %.3f; // cap centre at +18 and at the bottom\n" % (ed(FADER_TOP), ed(FADER_BOTTOM)))
        fh.write("inline constexpr double kFaderMarkBottomPos = %.3f; // must equal kFaderMarkBottom\n" % MARK_BOTTOM_POS)
        fh.write("inline constexpr double kOutTopY = %.3f, kOutBottomY = %.3f; // printed +18 (0 dBFS) and -24 (-42 dBFS)\n" % (ed(OUT_TOP_Y), ed(OUT_BOTTOM_Y)))
        for i, (cx0, cx1) in enumerate(OUT_COLS):
            fh.write("inline constexpr double kOutCol%dX0 = %.3f, kOutCol%dX1 = %.3f;\n" % (i, ed(cx0), i, ed(cx1)))
        for i, r in enumerate(GR):
            fh.write("inline constexpr double kGrTop%d = %.3f, kGrBottom%d = %.3f; // the 0 and -24 marks\n" % (i, ed(gr_mark_y(r, 0)), i, ed(gr_mark_y(r, 4))))
        fh.write("inline constexpr double kVuPivotX = %.3f, kVuPivotY = %.3f, kVuRadius = %.3f, kVuSweepDeg = %.3f;\n"
                 % (ed(VU_PIVOT[0]), ed(VU_PIVOT[1]), ed(VU_R), VU_SWEEP))
        fh.write("inline constexpr double kInsBoxInset = %.3f;\n" % ed(5))
        fh.write("struct Pt { double x, y; };\n")
        fh.write("struct KnobGeo { Pt c; double cap, dots; bool amber; };\n")
        for name, (cx, cy), g in KNOBS:
            fh.write("inline constexpr KnobGeo kG%s{{%.3f, %.3f}, %.3f, %.3f, %s};\n"
                     % (name, ed(cx), ed(cy), ed(CAP[g][0]), ed(CAP[g][1]), "true" if name in AMBER_KNOBS else "false"))
        fh.write("inline constexpr unsigned kModuleRgb[6][3] = {%s};\n" % ", ".join("{%d, %d, %d}" % c for c in MOD_RGB))
        fh.write("} // namespace hem::cmatrix::layout\n")
    if preview:
        pv = bgs.copy()
        for name in ("BtnPreEnable", "BtnPreStereo", "BtnEqEnable", "BtnEqStereo", "BtnSatOdd", "BtnBumpP2", "BtnLowShelf", "BtnLmParam",
                     "BtnB1Comp", "BtnCharVca", "BtnScHp", "BtnGtGate", "BtnGateScHp", "BtnVuIn", "BtnMonStereo", "BtnLimiter",
                     "BtnTabLink", "BtnLinkOn", "BtnKeyHp", "BtnFocusCurrent", "BtnMaster", "BtnPrePower", "BtnEqPower", "BtnB1Listen"):
            fs, x, y = sprites[name]
            pv.alpha_composite(fs[1], (int(round(x)), int(round(y))))
        for i, (x0, y0, x1, y1) in enumerate(slots):
            t = Image.open(os.path.join(OUT, "tab_%d.png" % i)).convert("RGBA")
            pv.alpha_composite(t, (int(round(ed(x0) - tile_pad * S)), int(round(ed(y0) - tile_pad * S))))
        for name, f in FADERS.items():
            y = ed(FADER_TOP + (FADER_BOTTOM - MARK_BOTTOM_POS * span - FADER_TOP) * 3 / 7.0)
            pv.alpha_composite(caps, (int(round(ed(f["cx"]) - caps.size[0] / 2)), int(round(y - caps.size[1] / 2 + 1.5))))
        pv.convert("RGB").save(preview)
    print("channelmatrix assets written:", W, "x", H, "-", len(os.listdir(OUT)), "files")


if __name__ == "__main__":
    main()

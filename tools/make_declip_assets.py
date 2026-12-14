#!/usr/bin/env python3
# HEM Declip Live - builds the editor resources from Steve's faceplate art.
# Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#
#   python3 tools/make_declip_assets.py [--preview out.png]
# Inputs : art/faceplates/7_Declip_Live___empty_plate.jpg, 6_Analysis_Meters___Declip___controls_sheet.jpg
#          (README-FACEPLATES.txt: Declip Live = plate 7, finished look 8, controls sheet 6)
# Outputs: plugins/declip/resource/*.png and plugins/declip/source/DeclipLayout.h
#
# Art fixes made here (README-FACEPLATES.txt):
#   - the screen's printed graticule, both meter boxes' printed scales (+6 .. -48 and +6 .. -18 dB) and the LATENCY
#     box's printed "ms" are covered; the scope, meters with their real scales and the measured latency are drawn in code
#   - knob caps come from the first knob's cap only (its orange value arc would turn with the cap); the value arc is
#     drawn in code
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hem_art as A  # noqa: E402
from PIL import Image  # noqa: E402

OUT = os.path.join(A.ROOT, "plugins", "declip", "resource")
LAYOUT = os.path.join(A.ROOT, "plugins", "declip", "source", "DeclipLayout.h")

PX0, PY0, PX1, PY1 = 103, 260, 2473, 1230
S = 0.6


def ed(x, y):
    return ((x - PX0) * S, (y - PY0) * S)


KNOBS = {
    "KnobThreshold": (434, 1040),
    "KnobCurve": (648, 1040),
    "KnobPunch": (862, 1040),
    "KnobHf": (1714, 1040),
    "KnobTrim": (1926, 1040),
    "KnobBudget": (2138, 1040),
}
SOCKET_R = 60
SLIDERS = {"SliderMix": (1087, 1491, 978)}
TOGGLES = {"ToggleAuto": (1091, 1093), "ToggleBypass": (1222, 1093), "ToggleDelta": (1352, 1093)}
BUTTONS = {"BtnLock": (1482, 1092)}
BUTTON_SIZE = 80
SCREEN = (754, 438, 1824, 874)
METERS_IN = (414, 486, 650, 876)
METERS_OUT = (1926, 486, 2162, 762)
LATENCY = (1926, 806, 2162, 882)


def main():
    preview = None
    if "--preview" in sys.argv:
        preview = sys.argv[sys.argv.index("--preview") + 1]
    os.makedirs(OUT, exist_ok=True)
    plate = A.art("7_Declip_Live___empty_plate.jpg")
    sheet = A.art("6_Analysis_Meters___Declip___controls_sheet.jpg")

    bg = plate.copy()
    for box in (SCREEN, METERS_IN, METERS_OUT, LATENCY):
        A.cover(bg, box, radius=6)

    crop = bg.crop((PX0, PY0, PX1, PY1))
    W, H = int((PX1 - PX0) * S), int((PY1 - PY0) * S)
    crop = crop.resize((W, H), Image.LANCZOS).convert("RGB")
    crop.save(os.path.join(OUT, "declip_bg.png"), optimize=True)

    knob_px = int(round(SOCKET_R * 2 * S))
    # first knob's cap; its orange pointer sits about 48 degrees right of 12 o'clock
    strip = A.knob_filmstrip(sheet, (420, 240), 88, knob_px, frames=128, start_deg=-135.0 - 48.0, end_deg=135.0 - 48.0)
    strip.save(os.path.join(OUT, "knob_cap.png"), optimize=True)

    handle_w, handle_h = int(round(96 * S)), int(round(60 * S))
    handle = A.keyed_sprite(sheet, (870, 485), 92, 55, handle_w, handle_h)
    handle.save(os.path.join(OUT, "slider_handle.png"), optimize=True)

    tog_px = int(round(80 * S))
    t_on = A.keyed_sprite(sheet, (1053, 672), 70, 70, tog_px, tog_px)    # lever up
    t_off = A.keyed_sprite(sheet, (1288, 672), 70, 70, tog_px, tog_px)   # lever down
    A.vstrip([t_off, t_on]).save(os.path.join(OUT, "toggle.png"), optimize=True)

    btn_px = int(round(BUTTON_SIZE * S))
    lit = A.keyed_sprite(sheet, (1287, 865), 65, 65, btn_px, btn_px)
    A.vstrip([A.darken(lit, 0.32), lit]).save(os.path.join(OUT, "btn_lock.png"), optimize=True)

    items = []
    for name, (x, y) in KNOBS.items():
        ex, ey = ed(x, y)
        items.append((name, ex - knob_px / 2, ey - knob_px / 2, knob_px, knob_px))
    for name, (x0, x1, y) in SLIDERS.items():
        ex0, ey = ed(x0, y)
        ex1, _ = ed(x1, y)
        items.append((name, ex0 - handle_w / 2, ey - handle_h / 2, ex1 - ex0 + handle_w, handle_h))
    for name, (x, y) in TOGGLES.items():
        ex, ey = ed(x, y)
        items.append((name, ex - tog_px / 2, ey - tog_px / 2, tog_px, tog_px))
    for name, (x, y) in BUTTONS.items():
        ex, ey = ed(x, y)
        items.append((name, ex - btn_px / 2, ey - btn_px / 2, btn_px, btn_px))
    for name, box in (("Screen", SCREEN), ("MetersIn", METERS_IN), ("MetersOut", METERS_OUT), ("Latency", LATENCY)):
        x0, y0 = ed(box[0], box[1])
        x1, y1 = ed(box[2], box[3])
        items.append((name, x0, y0, x1 - x0, y1 - y0))
    A.write_layout_header(LAYOUT, "hem::declip::layout", items, (W, H))

    if preview:
        pv = crop.convert("RGBA")
        lay = {n: (x, y, w, h) for n, x, y, w, h in items}
        for i, name in enumerate(KNOBS):
            fr = strip.crop((0, knob_px * (i * 25), knob_px, knob_px * (i * 25 + 1)))
            x, y, _, _ = lay[name]
            pv.alpha_composite(fr, (int(round(x)), int(round(y))))
        for name in SLIDERS:
            x, y, w, h = lay[name]
            pv.alpha_composite(handle, (int(round(x + (w - handle_w) / 2)), int(round(y))))
        for i, name in enumerate(TOGGLES):
            x, y, _, _ = lay[name]
            pv.alpha_composite(t_on if i % 2 == 0 else t_off, (int(round(x)), int(round(y))))
        x, y, _, _ = lay["BtnLock"]
        pv.alpha_composite(lit, (int(round(x)), int(round(y))))
        pv.save(preview)
    print("declip assets written:", W, "x", H)


if __name__ == "__main__":
    main()

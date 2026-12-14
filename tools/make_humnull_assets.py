#!/usr/bin/env python3
# HEM Hum Null - builds the editor resources from Steve's faceplate art.
# Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#
#   python3 tools/make_humnull_assets.py [--preview out.png]
# Inputs : art/faceplates/18_Hum_Null___empty_plate.jpg, 15_Resonance_Guard_or_Hum_Null___controls_sheet__NULL_LOCK_.jpg
# Outputs: plugins/humnull/resource/*.png and plugins/humnull/source/HumLayout.h
#
# Art fixes made here (README-FACEPLATES.txt):
#   - the screen's baked-in frequency axis ("20 50 100 120 180 200 250 200 300 300", top label "00") and its fake
#     curves are covered; the real spectrum and a correct axis are drawn in code
#   - both meters' fake segments and scales are covered; real meters are drawn in code
#   - WHINE FILTER reads OFF / 1 - 20 kHz (the knob's real range; a TV/monitor whine sits near 15.7 kHz)
#   - BANDWIDTH is the frequency-tracking range: +-0.05 Hz to +-1 Hz (not NARROW / DEEP / WIDE)
#   - DECAY / SMOOTH reads 0.25 s / 8 s: the averaging time of the hum model
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hem_art as A  # noqa: E402
from PIL import Image  # noqa: E402

OUT = os.path.join(A.ROOT, "plugins", "humnull", "resource")
LAYOUT = os.path.join(A.ROOT, "plugins", "humnull", "source", "HumLayout.h")

PX0, PY0, PX1, PY1 = 103, 280, 2473, 1172
S = 0.6


def ed(x, y):
    return ((x - PX0) * S, (y - PY0) * S)


KNOBS = {
    "KnobBase": (467, 523),
    "KnobDepth": (467, 767),
    "KnobHarmonics": (466, 1010),
    "KnobWhine": (2106, 519),
    "KnobBandwidth": (2106, 764),
    "KnobDecay": (2106, 1010),
}
SOCKET_R = 62
SLIDERS = {"SliderAdapt": (918, 1145, 1034)}
TOGGLES = {"ToggleMode": (1286, 1024), "ToggleBypass": (1454, 1024), "ToggleListen": (1622, 1024)}
BUTTONS = {"BtnLock": (1837, 1024)}
BUTTON_SIZE = 80
SCREEN = (910, 500, 1666, 914)
METERS = (646, 540, 836, 924)
BUDGET = (1744, 550, 1932, 880)


def main():
    preview = None
    if "--preview" in sys.argv:
        preview = sys.argv[sys.argv.index("--preview") + 1]
    os.makedirs(OUT, exist_ok=True)
    plate = A.art("18_Hum_Null___empty_plate.jpg")
    sheet = A.art("15_Resonance_Guard_or_Hum_Null___controls_sheet__NULL_LOCK_.jpg")

    bg = plate.copy()
    A.cover(bg, SCREEN, radius=6)
    A.cover(bg, METERS, radius=6)
    A.cover(bg, BUDGET, radius=6)

    def relabel(cx, cy, w, h, text, px=22):
        box = (cx - w / 2 - 6, cy - h / 2 - 4, cx + w / 2 + 6, cy + h / 2 + 4)
        A.inpaint_rows(bg, box)
        if text:
            A.text_centered(bg, (cx, cy), text, px)

    relabel(2108, 603, 170, 24, "OFF  /  1 - 20 kHz", 17)
    relabel(2108, 847, 250, 24, "±0.05 Hz  •  ±1 Hz", 17)
    relabel(2040, 1091, 70, 24, "0.25 s", 17)
    relabel(2196, 1091, 110, 24, "8 s", 17)

    crop = bg.crop((PX0, PY0, PX1, PY1))
    W, H = int((PX1 - PX0) * S), int((PY1 - PY0) * S)
    crop = crop.resize((W, H), Image.LANCZOS).convert("RGB")
    crop.save(os.path.join(OUT, "humnull_bg.png"), optimize=True)

    knob_px = int(round(SOCKET_R * 2 * S))
    # the cap face of the first knob on sheet 15 (its dot sits about 13 degrees left of 12 o'clock)
    strip = A.knob_filmstrip(sheet, (264, 219), 97, knob_px, frames=128, start_deg=-135.0 + 13.0, end_deg=135.0 + 13.0)
    strip.save(os.path.join(OUT, "knob_cap.png"), optimize=True)

    handle_w, handle_h = int(round(72 * S)), int(round(44 * S))
    handle = A.keyed_sprite(sheet, (264, 531), 112, 58, handle_w, handle_h)
    handle.save(os.path.join(OUT, "slider_handle.png"), optimize=True)

    tog_px = int(round(80 * S))
    t_on = A.keyed_sprite(sheet, (283, 762), 80, 80, tog_px, tog_px)        # lever up
    t_off = t_on.transpose(Image.FLIP_TOP_BOTTOM)                           # lever down
    A.vstrip([t_off, t_on]).save(os.path.join(OUT, "toggle.png"), optimize=True)

    btn_px = int(round(BUTTON_SIZE * S))
    lit = A.keyed_sprite(sheet, (294, 1007), 86, 86, btn_px, btn_px)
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
    for name, box in (("Screen", SCREEN), ("Meters", METERS), ("Budget", BUDGET)):
        x0, y0 = ed(box[0], box[1])
        x1, y1 = ed(box[2], box[3])
        items.append((name, x0, y0, x1 - x0, y1 - y0))
    lx, ly = ed(1774, 899)
    items.append(("WhineLamp", lx - 6, ly - 6, 12, 12))
    A.write_layout_header(LAYOUT, "hem::hum::layout", items, (W, H))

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
            pv.alpha_composite(t_on if i % 2 else t_off, (int(round(x)), int(round(y))))
        x, y, _, _ = lay["BtnLock"]
        pv.alpha_composite(lit, (int(round(x)), int(round(y))))
        pv.save(preview)
    print("hum null assets written:", W, "x", H)


if __name__ == "__main__":
    main()

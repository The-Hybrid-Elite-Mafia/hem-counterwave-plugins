#!/usr/bin/env python3
# HEM Haze Clean - builds the editor resources from Steve's faceplate art.
# Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#
#   python3 tools/make_haze_assets.py [--preview out.png]
# Inputs : art/faceplates/10_Haze_Clean___empty_plate.jpg, 9_Extra_controls_sheet__green_cyan_knobs__scope_.jpg
#          (README-FACEPLATES.txt: Haze Clean = plate 10, finished look 11, controls sheet 9)
# Outputs: plugins/haze/resource/*.png and plugins/haze/source/HazeLayout.h
#
# Art fixes made here (README-FACEPLATES.txt):
#   - the meter boxes' printed scale (0 .. -48 dB, uneven steps) is covered; real meters with their own scale are drawn
#     in code (INPUT peak dBFS, HAZE REDUCTION dB)
#   - THRESHOLD reads -6 dB / +6 dB: it scales the haze-floor estimate around the app's value (0 dB), it is not a
#     -60 .. 0 dB gate threshold
#   - the screen, budget column and SHIMMER INDEX box are covered and drawn in code; the finished look's spectrum
#     labels ("18 kHz" twice) are not used - the code draws its own frequency scale
#   - knob caps come from the plain cap on the sheet (the sheet's coloured value arcs would turn with the cap); the
#     value arc is drawn in code
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hem_art as A  # noqa: E402
from PIL import Image  # noqa: E402

OUT = os.path.join(A.ROOT, "plugins", "haze", "resource")
LAYOUT = os.path.join(A.ROOT, "plugins", "haze", "source", "HazeLayout.h")

PX0, PY0, PX1, PY1 = 103, 280, 2473, 1212
S = 0.6


def ed(x, y):
    return ((x - PX0) * S, (y - PY0) * S)


KNOBS = {
    "KnobThreshold": (453, 549),
    "KnobDepth": (453, 791),
    "KnobFocus": (453, 1036),
    "KnobTransient": (2117, 549),
    "KnobSmoothing": (2117, 791),
    "KnobBudget": (2117, 1036),
}
SOCKET_R = 62
SLIDERS = {"SliderMix": (893, 1136, 1072)}
TOGGLES = {"ToggleMode": (1285, 1072), "ToggleBypass": (1461, 1072), "ToggleListen": (1633, 1072)}
BUTTONS = {"BtnAutoClean": (1847, 1072)}
BUTTON_SIZE = 84
SCREEN = (868, 479, 1710, 974)
METERS = (631, 533, 811, 958)
BUDGET = (1790, 535, 1905, 830)
SHIMMER = (1772, 858, 1927, 938)


def main():
    preview = None
    if "--preview" in sys.argv:
        preview = sys.argv[sys.argv.index("--preview") + 1]
    os.makedirs(OUT, exist_ok=True)
    plate = A.art("10_Haze_Clean___empty_plate.jpg")
    sheet = A.art("9_Extra_controls_sheet__green_cyan_knobs__scope_.jpg")

    bg = plate.copy()
    for box in (SCREEN, METERS, BUDGET, SHIMMER):
        A.cover(bg, box, radius=6)

    def relabel(cx, cy, w, h, text, px=20):
        box = (cx - w / 2 - 6, cy - h / 2 - 4, cx + w / 2 + 6, cy + h / 2 + 4)
        A.inpaint_rows(bg, box)
        if text:
            A.text_centered(bg, (cx, cy), text, px)

    relabel(377, 620, 46, 22, "-6 dB", 20)
    relabel(533, 620, 56, 22, "+6 dB", 20)

    crop = bg.crop((PX0, PY0, PX1, PY1))
    W, H = int((PX1 - PX0) * S), int((PY1 - PY0) * S)
    crop = crop.resize((W, H), Image.LANCZOS).convert("RGB")
    crop.save(os.path.join(OUT, "haze_bg.png"), optimize=True)

    knob_px = int(round(SOCKET_R * 2 * S))
    # plain cap (6th knob on the sheet), cyan dot at 12 o'clock
    strip = A.knob_filmstrip(sheet, (2370, 225), 80, knob_px, frames=128, start_deg=-135.0, end_deg=135.0)
    strip.save(os.path.join(OUT, "knob_cap.png"), optimize=True)

    handle_w, handle_h = int(round(52 * S)), int(round(94 * S))
    handle = A.keyed_sprite(sheet, (1001, 487), 40, 72, handle_w, handle_h)
    handle.save(os.path.join(OUT, "slider_handle.png"), optimize=True)

    tog_px = int(round(80 * S))
    t_off = A.keyed_sprite(sheet, (815, 715), 70, 70, tog_px, tog_px)     # lever down
    t_on = t_off.transpose(Image.FLIP_TOP_BOTTOM)                         # lever up
    A.vstrip([t_off, t_on]).save(os.path.join(OUT, "toggle.png"), optimize=True)

    btn_px = int(round(BUTTON_SIZE * S))
    lit = A.keyed_sprite(sheet, (1505, 720), 68, 68, btn_px, btn_px)
    A.vstrip([A.darken(lit, 0.32), lit]).save(os.path.join(OUT, "btn_autoclean.png"), optimize=True)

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
    for name, box in (("Screen", SCREEN), ("Meters", METERS), ("Budget", BUDGET), ("Shimmer", SHIMMER)):
        x0, y0 = ed(box[0], box[1])
        x1, y1 = ed(box[2], box[3])
        items.append((name, x0, y0, x1 - x0, y1 - y0))
    A.write_layout_header(LAYOUT, "hem::haze::layout", items, (W, H))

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
        x, y, _, _ = lay["BtnAutoClean"]
        pv.alpha_composite(lit, (int(round(x)), int(round(y))))
        pv.save(preview)
    print("haze assets written:", W, "x", H)


if __name__ == "__main__":
    main()

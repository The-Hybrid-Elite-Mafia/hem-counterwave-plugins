#!/usr/bin/env python3
# HEM Analysis Meters - builds the editor resources from Steve's faceplate art.
# Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#
#   python3 tools/make_analysis_assets.py [--preview out.png]
# Inputs : art/faceplates/4_Analysis_Meters___empty_plate.jpg, 21_Analysis_Meters___controls_sheet.jpg
#          (README-FACEPLATES.txt: Analysis Meters = plate 4, finished look 5, controls sheet 21)
# Outputs: plugins/analysis/resource/*.png and plugins/analysis/source/AnalysisLayout.h
#
# Art fixes made here (README-FACEPLATES.txt):
#   - the ARTIFACT MAP's printed axes (time in "ms", which a song map is not) and grid are covered; the real map with
#     its real time / frequency axes is drawn in code
#   - the DNA box's printed grid, the meter columns with their printed scales (+6 .. -60 with uneven steps, and a
#     "CORRECTION BUDGET" scale that reads 0.0 dB twice) are covered; real scales are drawn in code
#   - "DNA SCORE" becomes "DNA USED": the app gives no score, it gives the worst DNA criterion as a share of its limit
#   - knob caps come from the second knob's cap only (its value arc would turn with the cap); arcs are drawn in code
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hem_art as A  # noqa: E402
from PIL import Image  # noqa: E402

OUT = os.path.join(A.ROOT, "plugins", "analysis", "resource")
LAYOUT = os.path.join(A.ROOT, "plugins", "analysis", "source", "AnalysisLayout.h")

PX0, PY0, PX1, PY1 = 103, 300, 2473, 1190
S = 0.6


def ed(x, y):
    return ((x - PX0) * S, (y - PY0) * S)


KNOBS = {
    "KnobScale": (452, 1042),
    "KnobWindow": (720, 1042),
    "KnobWeighting": (1854, 1042),
    "KnobTarget": (2122, 1042),
}
SOCKET_R = 56
SLIDERS = {"SliderBalance": (1390, 1494, 1050)}
TOGGLES = {"ToggleDisplay": (997, 1049), "ToggleBypass": (1142, 1049), "ToggleMonitor": (1287, 1049)}
BUTTONS = {"BtnReset": (1585, 1050)}
BUTTON_SIZE = 58
MAP = (342, 543, 858, 904)
DNA = (952, 548, 1624, 804)
NEEDLE_L = (948, 848, 1134, 942)
READ_L = (1156, 884, 1262, 934)
NEEDLE_R = (1308, 848, 1494, 942)
READ_R = (1516, 884, 1628, 934)
METERS = (1712, 566, 2090, 908)
BUDGET = (2102, 620, 2218, 672)
DNA_USED = (2102, 772, 2218, 824)


def main():
    preview = None
    if "--preview" in sys.argv:
        preview = sys.argv[sys.argv.index("--preview") + 1]
    os.makedirs(OUT, exist_ok=True)
    plate = A.art("4_Analysis_Meters___empty_plate.jpg")
    sheet = A.art("21_Analysis_Meters___controls_sheet.jpg")

    bg = plate.copy()
    for box in (MAP, DNA, METERS):  # the needle, readout, BUDGET and DNA boxes are blank on the plate
        A.cover(bg, box, radius=6)
    A.inpaint_rows(bg, (2100, 741, 2220, 764))
    A.text_centered(bg, (2160, 752), "DNA USED", 21)

    crop = bg.crop((PX0, PY0, PX1, PY1))
    W, H = int((PX1 - PX0) * S), int((PY1 - PY0) * S)
    crop = crop.resize((W, H), Image.LANCZOS).convert("RGB")
    crop.save(os.path.join(OUT, "analysis_bg.png"), optimize=True)

    knob_px = int(round(SOCKET_R * 2 * S))
    # second knob's cap, its amber dot at 12 o'clock; the selector knobs use a narrower sweep (FilmKnob::setSweep)
    strip = A.knob_filmstrip(sheet, (660, 230), 95, knob_px, frames=128, start_deg=-135.0, end_deg=135.0)
    strip.save(os.path.join(OUT, "knob_cap.png"), optimize=True)

    handle_w, handle_h = int(round(46 * S)), int(round(24 * S))
    handle = A.keyed_sprite(sheet, (241, 506), 121, 62, handle_w, handle_h)
    handle.save(os.path.join(OUT, "slider_handle.png"), optimize=True)

    tog_px = int(round(76 * S))
    t_on = A.keyed_sprite(sheet, (230, 720), 85, 85, tog_px, tog_px)    # lever up
    t_off = A.keyed_sprite(sheet, (660, 725), 85, 85, tog_px, tog_px)   # lever down
    A.vstrip([t_off, t_on]).save(os.path.join(OUT, "toggle.png"), optimize=True)

    btn_px = int(round(BUTTON_SIZE * S))
    lit = A.keyed_sprite(sheet, (1514, 725), 85, 85, btn_px, btn_px)
    A.vstrip([A.darken(lit, 0.32), lit]).save(os.path.join(OUT, "btn_reset.png"), optimize=True)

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
    for name, box in (("Map", MAP), ("Dna", DNA), ("NeedleL", NEEDLE_L), ("ReadL", READ_L), ("NeedleR", NEEDLE_R),
                      ("ReadR", READ_R), ("Meters", METERS), ("Budget", BUDGET), ("DnaUsed", DNA_USED)):
        x0, y0 = ed(box[0], box[1])
        x1, y1 = ed(box[2], box[3])
        items.append((name, x0, y0, x1 - x0, y1 - y0))
    A.write_layout_header(LAYOUT, "hem::analysis::layout", items, (W, H))

    if preview:
        pv = crop.convert("RGBA")
        lay = {n: (x, y, w, h) for n, x, y, w, h in items}
        for i, name in enumerate(KNOBS):
            fr = strip.crop((0, knob_px * (i * 30), knob_px, knob_px * (i * 30 + 1)))
            x, y, _, _ = lay[name]
            pv.alpha_composite(fr, (int(round(x)), int(round(y))))
        for name in SLIDERS:
            x, y, w, h = lay[name]
            pv.alpha_composite(handle, (int(round(x + (w - handle_w) / 2)), int(round(y))))
        for i, name in enumerate(TOGGLES):
            x, y, _, _ = lay[name]
            pv.alpha_composite(t_on if i % 2 == 0 else t_off, (int(round(x)), int(round(y))))
        x, y, _, _ = lay["BtnReset"]
        pv.alpha_composite(lit, (int(round(x)), int(round(y))))
        pv.save(preview)
    print("analysis assets written:", W, "x", H)


if __name__ == "__main__":
    main()

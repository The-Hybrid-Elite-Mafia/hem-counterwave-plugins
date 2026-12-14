#!/usr/bin/env python3
# HEM Sibilance Zero - builds the editor resources from Steve's faceplate art.
# Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#
#   python3 tools/make_sibilance_assets.py [--preview out.png]
# Inputs : art/faceplates/19_Sibilance_Zero___empty_plate.jpg (background), 20_Sibilance_Zero___controls_sheet__AUTO_.jpg
# Outputs: plugins/sibilance/resource/*.png and plugins/sibilance/source/SibilanceLayout.h
#
# Art fixes made here (README-FACEPLATES.txt: meters, screens and numbers in the art are pictures only):
#   - the screen's fake spectrum / curve and both meters' fake segments and dB scales (which read -24, -36, -36, -48)
#     are covered; real values are drawn in code
#   - THRESHOLD is the level above the band's usual level, so its ends read 0 / 15 dB (not -60 / 0 dB)
#   - FREQUENCY moves the lower edge of the band (4.5 to 8 kHz; the top stays at 12 kHz), so its right end reads 8k Hz
#   - LOOKAHEAD sets 1 to 6 analysis frames, 11 to 64 ms (not 0 to 10 ms)
#   - DETECTION MODE (PEAK/RMS) becomes VOICE GATE (OFF / ON): what the switch really does
#   - SPEED / ATTACK becomes SPEED / RELEASE: the attack is fixed by the look-ahead, the knob sets the release
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hem_art as A  # noqa: E402
from PIL import Image  # noqa: E402

OUT = os.path.join(A.ROOT, "plugins", "sibilance", "resource")
LAYOUT = os.path.join(A.ROOT, "plugins", "sibilance", "source", "SibilanceLayout.h")

PX0, PY0, PX1, PY1 = 103, 340, 2473, 1140
S = 0.6


def ed(x, y):
    return ((x - PX0) * S, (y - PY0) * S)


# Control centres in plate pixels (socket centroids measured on the empty plate, 2576 x 1449).
KNOBS = {
    "KnobThreshold": (726, 506),
    "KnobRange": (723, 724),
    "KnobFrequency": (724, 952),
    "KnobShape": (1853, 500),
    "KnobSpeed": (1853, 730),
    "KnobBudget": (2108, 951),
}
SOCKET_R = 60
SLIDERS = {"SliderLookahead": (925, 1135, 990)}
TOGGLES = {"ToggleVoiceGate": (1284, 995), "ToggleBypass": (1454, 995), "ToggleListen": (1628, 995)}
BUTTONS = {"BtnAuto": (1855, 988)}
BUTTON_SIZE = 88
SCREEN = (914, 562, 1660, 887)
METERS = (356, 618, 562, 1040)          # input + GR meters, below their printed labels
BUDGET = (2018, 616, 2220, 835)          # correction budget meter, below its printed label


def main():
    preview = None
    if "--preview" in sys.argv:
        preview = sys.argv[sys.argv.index("--preview") + 1]
    os.makedirs(OUT, exist_ok=True)
    plate = A.art("19_Sibilance_Zero___empty_plate.jpg")
    sheet = A.art("20_Sibilance_Zero___controls_sheet__AUTO_.jpg")

    bg = plate.copy()
    A.cover(bg, SCREEN, radius=4)
    A.cover(bg, METERS, radius=6)
    A.cover(bg, BUDGET, radius=6)

    def relabel(cx, cy, w, h, text, px=22, rgb=None):
        box = (cx - w / 2 - 6, cy - h / 2 - 4, cx + w / 2 + 6, cy + h / 2 + 4)
        A.inpaint_rows(bg, box)
        if text:
            if rgb:
                A.text_centered(bg, (cx, cy), text, px, rgb=rgb)
            else:
                A.text_centered(bg, (cx, cy), text, px)

    relabel(656, 576, 44, 22, "0", 15)
    relabel(800, 576, 60, 22, "15 dB", 15)
    relabel(808, 1025, 70, 22, "8k Hz", 15)
    relabel(927, 1025, 60, 22, "11 ms", 15)
    relabel(1128, 1025, 66, 22, "64 ms", 15)
    relabel(1287, 1054, 210, 28, "VOICE GATE", 22)
    relabel(1287, 1077, 130, 22, "(OFF / ON)", 16)
    relabel(1857, 828, 200, 28, "SPEED / RELEASE", 22)

    crop = bg.crop((PX0, PY0, PX1, PY1))
    W, H = int((PX1 - PX0) * S), int((PY1 - PY0) * S)
    crop = crop.resize((W, H), Image.LANCZOS).convert("RGB")
    crop.save(os.path.join(OUT, "sibilance_bg.png"), optimize=True)

    # ---------------------------------------------------------------- sprites (sheet 20)
    knob_px = int(round(SOCKET_R * 2 * S))
    strip = A.knob_filmstrip(sheet, (1073, 219), 97, knob_px, frames=128)  # third knob: indicator at 12 o'clock
    strip.save(os.path.join(OUT, "knob_cap.png"), optimize=True)

    handle_w, handle_h = int(round(64 * S)), int(round(46 * S))  # kept clear of the end labels under the track
    handle = A.keyed_sprite(sheet, (183, 516), 90, 56, handle_w, handle_h)
    handle.save(os.path.join(OUT, "slider_handle.png"), optimize=True)

    tog_px = int(round(80 * S))
    t_off = A.keyed_sprite(sheet, (215, 769), 75, 75, tog_px, tog_px)   # lever down
    t_on = A.keyed_sprite(sheet, (644, 769), 75, 75, tog_px, tog_px)    # lever up
    A.vstrip([t_off, t_on]).save(os.path.join(OUT, "toggle.png"), optimize=True)

    btn_px = int(round(BUTTON_SIZE * S))
    lit = A.keyed_sprite(sheet, (215, 1024), 86, 86, btn_px, btn_px)
    A.vstrip([A.darken(lit, 0.32), lit]).save(os.path.join(OUT, "btn_auto.png"), optimize=True)

    # ---------------------------------------------------------------- layout header (editor pixels)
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
    A.write_layout_header(LAYOUT, "hem::sib::layout", items, (W, H))

    if preview:
        pv = crop.convert("RGBA")
        lay = {n: (x, y, w, h) for n, x, y, w, h in items}
        fr = strip.crop((0, knob_px * 64, knob_px, knob_px * 65))
        for name in KNOBS:
            x, y, _, _ = lay[name]
            pv.alpha_composite(fr, (int(round(x)), int(round(y))))
        for name in SLIDERS:
            x, y, w, h = lay[name]
            pv.alpha_composite(handle, (int(round(x + (w - handle_w) / 2)), int(round(y))))
        for i, name in enumerate(TOGGLES):
            x, y, _, _ = lay[name]
            pv.alpha_composite(t_on if i % 2 else t_off, (int(round(x)), int(round(y))))
        x, y, _, _ = lay["BtnAuto"]
        pv.alpha_composite(lit, (int(round(x)), int(round(y))))
        pv.save(preview)
    print("sibilance assets written:", W, "x", H)


if __name__ == "__main__":
    main()

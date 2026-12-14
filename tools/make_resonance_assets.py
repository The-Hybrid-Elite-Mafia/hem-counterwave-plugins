#!/usr/bin/env python3
# HEM Resonance Guard - builds the editor resources from Steve's faceplate art.
# Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#
#   python3 tools/make_resonance_assets.py [--preview out.png]
# Inputs : art/faceplates/13_Resonance_Guard___empty_plate.jpg, 12_Haze_Clean___controls_sheet.jpg (the Resonance Guard
#          sheet: LOCK button; README-FACEPLATES.txt)
# Outputs: plugins/resonance/resource/*.png and plugins/resonance/source/ResonanceLayout.h
#
# Art fixes made here (README-FACEPLATES.txt):
#   - the screen's baked-in curves and its "+4dB above +18" scale are covered; the real spectrum, cut curve and a
#     correct scale are drawn in code
#   - both meter boxes' fake scales are covered; real meters are drawn in code
#   - THRESHOLD reads 3 dB / 15 dB (how far a peak stands above its neighbours), not -60 / 0 dB
#   - BAND SELECT CUSTOM -> WIDE (0.5 - 16 kHz); there is no custom band editor
#   - SHARPNESS top label SURGICAL -> +-1 BIN (the app's notch: half the cut on each neighbouring bin)
#   - RECOVERY labels FAST / 60 ms / SLOW (AUTO and NATURAL had no meaning in the engine)
#   - RESONANCE TONE / COLOR -> DEPTH (the slider is the amount of the cut; 0 % = nothing changes)
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hem_art as A  # noqa: E402
from PIL import Image, ImageDraw, ImageFilter  # noqa: E402

OUT = os.path.join(A.ROOT, "plugins", "resonance", "resource")
LAYOUT = os.path.join(A.ROOT, "plugins", "resonance", "source", "ResonanceLayout.h")

PX0, PY0, PX1, PY1 = 103, 280, 2473, 1172
S = 0.6


def ed(x, y):
    return ((x - PX0) * S, (y - PY0) * S)


KNOBS = {
    "KnobThreshold": (724, 559),
    "KnobSensitivity": (724, 762),
    "KnobBand": (724, 969),
    "KnobSharpness": (2094, 556),
    "KnobRecovery": (2094, 762),
    "KnobBudget": (2094, 969),
}
SOCKET_R = 62
SLIDERS = {"SliderDepth": (914, 1162, 1005)}
TOGGLES = {"ToggleDetection": (1278, 1002), "ToggleBypass": (1399, 1002), "ToggleHear": (1520, 1002)}
BUTTONS = {"BtnLock": (1641, 1002)}
BUTTON_SIZE = 74
SCREEN = (889, 502, 1687, 927)
METERS = (379, 533, 572, 1005)
BUDGET = (1762, 533, 1929, 889)
COUNT = (1795, 969, 1901, 1030)


def soft_cover(img, box, sample_from, feather=5):
    """Fills box with the plate colour sampled beside it, with a wide soft edge so no outline shows."""
    x0, y0, x1, y1 = box
    rgb = img.crop(sample_from).convert("RGB").resize((1, 1), Image.BOX).getpixel((0, 0))
    m = Image.new("L", img.size, 0)
    ImageDraw.Draw(m).rectangle((x0, y0, x1, y1), fill=255)
    m = m.filter(ImageFilter.GaussianBlur(feather))
    layer = Image.new("RGBA", img.size, rgb + (255,))
    layer.putalpha(m)
    img.alpha_composite(layer)


def main():
    preview = None
    if "--preview" in sys.argv:
        preview = sys.argv[sys.argv.index("--preview") + 1]
    os.makedirs(OUT, exist_ok=True)
    plate = A.art("13_Resonance_Guard___empty_plate.jpg")
    sheet = A.art("12_Haze_Clean___controls_sheet.jpg")

    bg = plate.copy()
    for box in (SCREEN, METERS, BUDGET, COUNT):
        A.cover(bg, box, radius=6)

    def relabel(cx, cy, w, h, text, px=20):
        box = (cx - w / 2 - 6, cy - h / 2 - 4, cx + w / 2 + 6, cy + h / 2 + 4)
        A.inpaint_rows(bg, box)
        if text:
            A.text_centered(bg, (cx, cy), text, px)

    relabel(660, 619, 50, 22, "3 dB", 17)
    relabel(792, 619, 64, 22, "15 dB", 17)
    # CUSTOM (measured 778-852 x 939-951) and NATURAL (2150-2216 x 816-831): the bullet dot and a knob tick sit right
    # next to them, so row inpainting smears; fill with the plate colour sampled on the same rows just beside the word.
    soft_cover(bg, (772, 936, 868, 954), (870, 936, 882, 956), 2)
    A.text_centered(bg, (806, 946), "WIDE", 17)
    relabel(2096, 481, 120, 24, "±1 BIN", 17)
    relabel(2096, 686, 70, 24, "60 ms", 17)
    soft_cover(bg, (2141, 815, 2228, 833), (2232, 812, 2246, 835), 2)
    A.text_centered(bg, (2183, 824), "SLOW", 17)
    relabel(1037, 1055, 270, 28, "DEPTH", 22)

    crop = bg.crop((PX0, PY0, PX1, PY1))
    W, H = int((PX1 - PX0) * S), int((PY1 - PY0) * S)
    crop = crop.resize((W, H), Image.LANCZOS).convert("RGB")
    crop.save(os.path.join(OUT, "resonance_bg.png"), optimize=True)

    knob_px = int(round(SOCKET_R * 2 * S))
    # cap face of the first knob on the sheet; its dot sits about 152 degrees left of 12 o'clock
    strip = A.knob_filmstrip(sheet, (210, 195), 90, knob_px, frames=128, start_deg=-135.0 + 152.0, end_deg=135.0 + 152.0)
    strip.save(os.path.join(OUT, "knob_cap.png"), optimize=True)

    handle_w, handle_h = int(round(80 * S)), int(round(46 * S))
    handle = A.keyed_sprite(sheet, (258, 572), 112, 64, handle_w, handle_h)
    handle.save(os.path.join(OUT, "slider_handle.png"), optimize=True)

    tog_px = int(round(80 * S))
    t_on = A.keyed_sprite(sheet, (250, 863), 82, 82, tog_px, tog_px)       # lever up
    t_off = t_on.transpose(Image.FLIP_TOP_BOTTOM)                          # lever down
    A.vstrip([t_off, t_on]).save(os.path.join(OUT, "toggle.png"), optimize=True)

    btn_px = int(round(BUTTON_SIZE * S))
    lit = A.keyed_sprite(sheet, (250, 1210), 100, 100, btn_px, btn_px)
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
    for name, box in (("Screen", SCREEN), ("Meters", METERS), ("Budget", BUDGET), ("Count", COUNT)):
        x0, y0 = ed(box[0], box[1])
        x1, y1 = ed(box[2], box[3])
        items.append((name, x0, y0, x1 - x0, y1 - y0))
    A.write_layout_header(LAYOUT, "hem::res::layout", items, (W, H))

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
    print("resonance assets written:", W, "x", H)


if __name__ == "__main__":
    main()

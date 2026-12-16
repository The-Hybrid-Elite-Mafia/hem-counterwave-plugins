#!/usr/bin/env python3
# HEM CounterWave Render - builds the editor resources from Steve's faceplate art.
# Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#
#   python3 tools/make_render_assets.py [--preview out.png]
# Inputs : art/faceplates/2_Render___empty_plate.jpg (background), 3_Render___controls_sheet.jpg (parts)
# Outputs: plugins/render/resource/*.png and plugins/render/source/RenderLayout.h
#
# Art fixes made here (README-FACEPLATES.txt):
#   - the two knobs both labelled THRESHOLD become DE-NOISE and DE-CLIP, with 0 / 100 end labels
#   - RESONANCE's "M6" end label becomes 100; the knob drives the whole spectral stage, so it reads SPECTRAL
#   - the fake spectrum / scope pictures in the screen are covered; real values are drawn in code
#   - the meters' fake dB scale and segments are covered; real meters are drawn in code
#   - the unlabelled top slider becomes the CLEAN MODE switch (GENTLE / DEEP); AUTO RESTORE becomes BUDGET GUARD (what it really does)
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hem_art as A  # noqa: E402
from PIL import Image  # noqa: E402

OUT = os.path.join(A.ROOT, "plugins", "render", "resource")
LAYOUT = os.path.join(A.ROOT, "plugins", "render", "source", "RenderLayout.h")

# Panel crop in plate pixels (2576 x 1449 art) and the editor scale.
PX0, PY0, PX1, PY1 = 109, 319, 2466, 1146
S = 0.6


GLASS_BOX = (138, 33, 1282, 464)  # inner glass of the rack panel, editor pixels


def ed(x, y):
    return ((x - PX0) * S, (y - PY0) * S)


# Control centres in plate pixels (measured on the empty plate: socket hole centroids / track ends).
KNOBS = {
    "KnobNoise": (905, 598),
    "KnobDeclip": (903, 818),
    "KnobDeclick": (1097, 822),
    "KnobHum": (1291, 822),
    "KnobSpectral": (1912, 596),
    "KnobSpace": (2104, 596),
}
SOCKET_R = 60                                    # cap radius on the plate
SLIDERS = {                                      # (x0, x1, y) track in plate pixels
    "SliderDeep": (1450, 1778, 826),
    "SliderDepth": (1036, 1368, 996),
    "SliderGain": (1450, 1778, 996),
}
TOGGLES = {"ToggleGuard": (906, 996), "ToggleBypass": (1911, 996), "ToggleMonitor": (2105, 996)}
BUTTONS = {"BtnAnalyze": (1912, 824), "BtnRender": (2104, 824)}
BUTTON_SIZE = 128                                # lit square, plate pixels
SCREEN_MAIN = (1050, 531, 1580, 691)
SCREEN_SCOPE = (1594, 531, 1766, 609)
SCREEN_WAVE = (1594, 623, 1766, 692)
METERS = (406, 523, 756, 968)                    # area holding both meters (fake scale covered)


def main():
    preview = None
    if "--preview" in sys.argv:
        preview = sys.argv[sys.argv.index("--preview") + 1]
    os.makedirs(OUT, exist_ok=True)
    plate = A.art("2_Render___empty_plate.jpg")
    sheet = A.art("3_Render___controls_sheet.jpg")

    # ---------------------------------------------------------------- background fixes (plate pixels)
    bg = plate.copy()
    # screen: cover the fake spectrum and scope pictures with dark glass
    for box in (SCREEN_MAIN, SCREEN_SCOPE, SCREEN_WAVE):
        A.cover(bg, (box[0] + 2, box[1] + 2, box[2] - 2, box[3] - 2), radius=3)
    # meters: cover fake segments and dB scale
    A.cover(bg, METERS, radius=6)
    # wrong / misleading labels (cover with the surrounding panel colour, then engrave the real ones)
    def relabel(cx, cy, w, h, text, px=22, dy=None):
        box = (cx - w / 2 - 6, cy - h / 2 - 4, cx + w / 2 + 6, cy + h / 2 + 4)
        A.inpaint_rows(bg, box)
        if text:
            A.text_centered(bg, (cx, cy), text, px)
    relabel(905, 688, 150, 30, "DE-NOISE")
    relabel(905, 910, 150, 30, "DE-CLIP")
    # end labels "-" "+" of both former THRESHOLD knobs -> 0 / 100
    for (kx, ky) in (KNOBS["KnobNoise"], KNOBS["KnobDeclip"]):
        relabel(kx - 56, ky + 64, 26, 20, "0", 15)
        relabel(kx + 56, ky + 64, 40, 22, "100", 15)
    relabel(1912, 688, 190, 30, "SPECTRAL")
    relabel(1858, 664, 26, 20, "0", 15)
    relabel(1966, 664, 40, 22, "100", 15)
    relabel(905, 1052, 190, 30, "BUDGET GUARD")
    A.text_centered(bg, (1470, 772), "GENTLE", 17)
    A.text_centered(bg, (1760, 772), "DEEP", 17)
    A.text_centered(bg, (1614, 884), "CLEAN MODE", 19)
    relabel(2104, 688, 220, 30, "SPACE RECLAIM")  # wired since app Space Reclaim (v1.3.0): normal label colour

    crop = bg.crop((PX0, PY0, PX1, PY1))
    W, H = int((PX1 - PX0) * S), int((PY1 - PY0) * S)
    crop = crop.resize((W, H), Image.LANCZOS).convert("RGB")
    # Steve (2026-12-16): no white glare on the left corner / lighter right side; the glass is one colour like the middle
    A.flatten_glare(crop, GLASS_BOX)
    crop.save(os.path.join(OUT, "render_bg.png"), optimize=True)

    # ---------------------------------------------------------------- sprites
    knob_px = int(round(SOCKET_R * 2 * S))
    strip = A.knob_filmstrip(sheet, (650, 239), 90, knob_px, frames=128)
    strip.save(os.path.join(OUT, "knob_cap.png"), optimize=True)

    handle_w, handle_h = int(round(70 * S)), int(round(74 * S))
    handle = A.keyed_sprite(sheet, (450, 571), 72, 76, handle_w, handle_h)
    handle.save(os.path.join(OUT, "slider_handle.png"), optimize=True)

    tog_px = int(round(80 * S))
    t_off = A.keyed_sprite(sheet, (1080, 898), 85, 85, tog_px, tog_px)   # lever down
    t_on = A.keyed_sprite(sheet, (244, 898), 85, 85, tog_px, tog_px)     # lever up
    A.vstrip([t_off, t_on]).save(os.path.join(OUT, "toggle.png"), optimize=True)

    btn_px = int(round(BUTTON_SIZE * S))
    for name, centre in (("btn_analyze.png", (1919, 898)), ("btn_render.png", (2326, 898))):
        lit = A.keyed_sprite(sheet, centre, 122, 122, btn_px, btn_px)
        dim = A.darken(lit, 0.32)
        A.vstrip([dim, lit]).save(os.path.join(OUT, name), optimize=True)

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
    for name, box in (("ScreenMain", SCREEN_MAIN), ("ScreenScope", SCREEN_SCOPE), ("ScreenWave", SCREEN_WAVE), ("Meters", METERS)):
        x0, y0 = ed(box[0], box[1])
        x1, y1 = ed(box[2], box[3])
        items.append((name, x0, y0, x1 - x0, y1 - y0))
    items.append(("KnobRadius", 0, 0, knob_px, knob_px))
    A.write_layout_header(LAYOUT, "hem::render::layout", items, (W, H))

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
        for name, fn in (("BtnAnalyze", "btn_analyze.png"), ("BtnRender", "btn_render.png")):
            x, y, _, _ = lay[name]
            im = Image.open(os.path.join(OUT, fn))
            pv.alpha_composite(im.crop((0, btn_px, btn_px, 2 * btn_px)), (int(round(x)), int(round(y))))
        pv.save(preview)
    print("render assets written:", W, "x", H)


if __name__ == "__main__":
    main()

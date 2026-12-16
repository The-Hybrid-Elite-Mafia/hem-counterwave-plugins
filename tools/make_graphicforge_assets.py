#!/usr/bin/env python3
# HEM GraphicForge - builds the editor resources from Steve's faceplate mockup.
# Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#
#   python3 tools/make_graphicforge_assets.py [--preview out.png]
# Needs: Pillow, numpy, opencv-python-headless (build time only, never shipped).
# Input : art/mixing/graphicforge_mockup.png (1672 x 941, the AI mockup with every control painted in)
# Output: plugins/graphicforge/resource/*.png and plugins/graphicforge/source/GraphicForgeLayout.h
#
# What happens to the mockup (Steve: "remove the knobs, sliders, meters, cut them out, drop them back in"):
#   - the ten painted faders (caps, glowing fills, halos) are removed and the slots rebuilt empty; the fader cap is cut
#     out once (metal only, colour spill removed, soft drop shadow) and drawn live by the editor at the real value
#   - the painted dB readouts (ten band boxes, OUTPUT, TRIM PEAK, the preset name) are cleared; the editor prints the
#     real values in them
#   - the OUTPUT knob: the cap stays still (its light does not turn with it, like a real knob) and only the cyan pointer
#     turns: 128 frames from -130 to +130 degrees (the dial's printed -18 .. +18 dB)
#   - both VU needles are removed from the meter faces; the editor draws live needles on the printed dBFS scale
#   - every switch is rebuilt unlit in the plate; lit / unlit button sprites with their labels are rendered here
#   - MASTER BYPASS: lit sprite (processing) cut from the mockup, dark sprite made from it (bypassed)
#   - art fixes: the unexplained icon left of HELP becomes FLAT (all sliders to 0 dB); POLARITY gets L and R
import os
import sys

import cv2
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hem_art as A  # noqa: E402

SRC = os.path.join(A.ROOT, "art", "mixing", "graphicforge_mockup.png")
OUT = os.path.join(A.ROOT, "plugins", "graphicforge", "resource")
LAYOUT = os.path.join(A.ROOT, "plugins", "graphicforge", "source", "GraphicForgeLayout.h")
S = 0.75  # editor = mockup x 0.75 (1254 x 706)

BAND_X = [90, 257, 422, 584, 746, 910, 1074, 1240, 1404, 1567]  # slot centres, measured
SLOT_TOP, SLOT_BOTTOM = 199, 575
Y_P12, Y_0, Y_M12 = 212, 384, 564  # printed +12 / 0 / -12 tick rows
READOUT = [(c - 51, 584, c + 67, 629) for c in BAND_X]
KNOB_C, KNOB_R, POINTER_R0, POINTER_R1 = (752, 800), 52, 17, 55
OUT_BOX = (689, 861, 817, 898)
TRIM_BOX = (928, 772, 1050, 820)
TRIM_TEXT = (950, 781, 1028, 810)
VU = [  # face rect, needle (top, bottom) in the mockup
    ((1094, 741, 1268, 833), (1228, 776), (1209, 832)),
    ((1287, 741, 1461, 833), (1419, 775), (1399, 833)),
]
SWITCHES = {  # name: body rect in the mockup
    "BtnEqIn": (34, 756, 102, 830), "BtnEqOut": (111, 756, 179, 830),
    "BtnAnalogOn": (225, 756, 293, 830), "BtnAnalogOff": (302, 756, 370, 830),
    "BtnPolL": (422, 756, 492, 830), "BtnPolR": (502, 756, 572, 830),
}
LABELS = {"BtnEqIn": "IN", "BtnEqOut": "OUT", "BtnAnalogOn": "ON", "BtnAnalogOff": "OFF", "BtnPolL": "Ø L", "BtnPolR": "Ø R"}
TRAYS = [(22, 744, 190, 842), (214, 744, 382, 842), (410, 744, 584, 842)]
MASTER = (1493, 758, 1634, 855)
HOTSPOTS = {  # momentary buttons that stay as they are in the plate
    "HotPrev": (1056, 52, 1079, 94), "HotNext": (1182, 52, 1205, 94), "PresetName": (1083, 54, 1180, 92),
    "HotSave": (1222, 52, 1269, 95), "HotAB": (1280, 52, 1326, 95), "HotUndo": (1335, 52, 1381, 95),
    "HotRedo": (1392, 52, 1438, 95), "HotFlat": (1455, 52, 1492, 95), "HotHelp": (1499, 52, 1535, 95),
    "HotTrim": TRIM_BOX, "HotTrimReset": (926, 831, 1052, 871), "HotClipReset": (1211, 852, 1343, 894),
}
PRESET_TEXT = (1098, 58, 1166, 82)
AB_TEXT = (1284, 60, 1322, 82)
FLAT_ICON = (1458, 57, 1489, 89)


def to_np(img):
    return np.asarray(img.convert("RGB")).copy()


def inpaint(arr, mask, radius=5):
    return cv2.inpaint(arr, (mask > 0).astype(np.uint8) * 255, radius, cv2.INPAINT_TELEA)


def grain(arr, mask, amount=2.5, seed=1):
    rng = np.random.default_rng(seed)
    n = rng.normal(0.0, amount, arr.shape[:2])
    out = arr.astype(np.float32)
    out[mask > 0] += n[mask > 0][:, None]
    return np.clip(out, 0, 255).astype(np.uint8)


def rect_mask(shape, rects, grow=0):
    m = np.zeros(shape[:2], np.uint8)
    for x0, y0, x1, y1 in rects:
        m[max(0, y0 - grow):y1 + grow + 1, max(0, x0 - grow):x1 + grow + 1] = 1
    return m


def bright_mask(arr, box, thr, grow=2):
    x0, y0, x1, y1 = box
    m = np.zeros(arr.shape[:2], np.uint8)
    sub = arr[y0:y1, x0:x1].astype(int)
    lum = sub.max(axis=2)
    m[y0:y1, x0:x1] = (lum > thr).astype(np.uint8)
    if grow:
        m = cv2.dilate(m, np.ones((2 * grow + 1, 2 * grow + 1), np.uint8))
    return m


def supersampled(size, draw_fn, ss=4):
    big = Image.new("RGBA", (size[0] * ss, size[1] * ss), (0, 0, 0, 0))
    draw_fn(ImageDraw.Draw(big), ss)
    return big.resize(size, Image.LANCZOS)


def condensed_text(text, px, rgb, squeeze=0.86, glow=None, glow_px=3):
    """Text as an RGBA image (condensed bold, like the plate's labels)."""
    f = A.font(px * 3)
    d = ImageDraw.Draw(Image.new("L", (1, 1)))
    l, t, r, b = d.textbbox((0, 0), text, font=f)
    w, h = r - l, b - t
    pad = 8 * 3
    layer = Image.new("L", (w + 2 * pad, h + 2 * pad), 0)
    ImageDraw.Draw(layer).text((pad - l, pad - t), text, font=f, fill=255)
    layer = layer.resize((max(1, int(layer.size[0] * squeeze / 3)), max(1, layer.size[1] // 3)), Image.LANCZOS)
    out = Image.new("RGBA", layer.size, (0, 0, 0, 0))
    if glow:
        g = layer.filter(ImageFilter.GaussianBlur(glow_px))
        gl = Image.new("RGBA", layer.size, glow + (0,))
        gl.putalpha(g.point(lambda v: min(255, int(v * 1.4))))
        out.alpha_composite(gl)
    col = Image.new("RGBA", layer.size, rgb + (0,))
    col.putalpha(layer)
    out.alpha_composite(col)
    return out


def paste_center(dst, src, cx, cy):
    dst.alpha_composite(src, (int(round(cx - src.size[0] / 2)), int(round(cy - src.size[1] / 2))))


def build_background(src):
    arr = to_np(src)
    H, W = arr.shape[:2]
    # ---- faders: the slot, cap, fill and every bit of glow go; the plate around is rebuilt as plain brushed glass with
    # the same row colour and grain as the clean strip to the left of each slot (inpainting would drag the glow and the
    # white tick marks in), then the empty slot is drawn back
    rng = np.random.default_rng(5)
    for c in BAND_X:
        y0, y1 = SLOT_TOP - 2, 583
        x0, x1 = c - 44, c + 22
        ref = arr[y0:y1, c - 58:c - 46].astype(np.float32)
        rowmean = np.median(ref, axis=1)                             # (rows, 3); median: the screw heads do not count
        k = np.ones(15) / 15.0
        sm = np.stack([np.convolve(np.pad(rowmean[:, i], 7, mode="edge"), k, mode="valid") for i in range(3)], axis=1)
        std = float(ref.std(axis=(0, 1)).mean())
        noise = rng.normal(0.0, 1.0, (y1 - y0, x1 - x0)).astype(np.float32)
        noise = cv2.GaussianBlur(noise, (0, 0), 0.9) * std * 0.55
        fill = sm[:, None, :] + noise[..., None]
        alpha = np.ones((y1 - y0, x1 - x0), np.float32)
        for i in range(4):  # feathered edges
            f = (i + 1) / 5.0
            alpha[:, i] = np.minimum(alpha[:, i], f)
            alpha[:, -1 - i] = np.minimum(alpha[:, -1 - i], min(1.0, f * 2.5))
            alpha[i, :] = np.minimum(alpha[i, :], f)
        cur = arr[y0:y1, x0:x1].astype(np.float32)
        arr[y0:y1, x0:x1] = np.clip(cur * (1 - alpha[..., None]) + fill * alpha[..., None], 0, 255).astype(np.uint8)
        # any colour still left close to the slot (the cap's side tabs reach into the tick column)
        sub = arr[y0:y1, c - 50:c + 36].astype(int)
        m = np.zeros(arr.shape[:2], np.uint8)
        m[y0:y1, c - 50:c + 36] = ((sub.max(axis=2) - sub.min(axis=2)) > 30)
        arr = inpaint(arr, cv2.dilate(m, np.ones((3, 3), np.uint8)), 2)
        # the painted cap threw a shadow over the tick column: between the tick marks, darker-than-plate pixels get the
        # plate colour back (rows within 4 px of a tick keep the tick's own dark outline)
        ticks = [Y_P12 + k * (Y_0 - Y_P12) / 10.0 for k in range(11)] + [Y_0 + k * (Y_M12 - Y_0) / 10.0 for k in range(1, 11)]
        for y in range(Y_P12 - 6, y1):
            if min(abs(y - t) for t in ticks) <= 4:
                continue
            base = sm[y - y0]
            for x in range(c + 20, c + 36):
                if arr[y, x].astype(float).mean() < base.mean() - 4:
                    arr[y, x] = np.clip(base + rng.normal(0, std * 0.5), 0, 255).astype(np.uint8)
    img = Image.fromarray(arr).convert("RGBA")
    for c in BAND_X:
        slot = supersampled((40, SLOT_BOTTOM - SLOT_TOP + 20), lambda d, s: (
            d.rounded_rectangle((10 * s, 10 * s, 30 * s, (SLOT_BOTTOM - SLOT_TOP + 10) * s), radius=10 * s, fill=(70, 74, 82, 255)),
            d.rounded_rectangle((11 * s, 11 * s, 29 * s, (SLOT_BOTTOM - SLOT_TOP + 9) * s), radius=9 * s, fill=(4, 5, 7, 255)),
            d.rounded_rectangle((12 * s, 13 * s, 28 * s, (SLOT_BOTTOM - SLOT_TOP + 8) * s), radius=8 * s, fill=(10, 11, 14, 255)),
        ))
        shadow = slot.split()[3].filter(ImageFilter.GaussianBlur(3))
        sh = Image.new("RGBA", slot.size, (0, 0, 0, 0))
        sh.putalpha(shadow.point(lambda v: v * 3 // 5))
        img.alpha_composite(sh, (c - 20, SLOT_TOP - 9))
        img.alpha_composite(slot, (c - 20, SLOT_TOP - 10))
        # the 0 dB marker line beside the slot (the cap used to hide most of it)
        d = ImageDraw.Draw(img)
        d.line((c - 56, Y_0, c - 14, Y_0), fill=(150, 154, 160, 255), width=2)
        d.line((c + 14, Y_0, c + 19, Y_0), fill=(150, 154, 160, 255), width=2)
    arr = to_np(img)
    # ---- readouts: clear the printed text inside each box (the borders stay)
    boxes = [(x0 + 5, y0 + 5, x1 - 5, y1 - 5) for x0, y0, x1, y1 in READOUT]
    boxes.append((OUT_BOX[0] + 5, OUT_BOX[1] + 5, OUT_BOX[2] - 5, OUT_BOX[3] - 5))
    for b in boxes:
        arr = inpaint(arr, bright_mask(arr, b, 70, 2), 4)
    arr = inpaint(arr, rect_mask(arr.shape, [TRIM_TEXT]), 4)
    arr = inpaint(arr, bright_mask(arr, PRESET_TEXT, 60, 2), 4)
    arr = inpaint(arr, bright_mask(arr, AB_TEXT, 120, 1), 3)
    arr = inpaint(arr, rect_mask(arr.shape, [FLAT_ICON]), 5)
    # ---- VU needles
    for (fx0, fy0, fx1, fy1), top, bot in VU:
        m = np.zeros(arr.shape[:2], np.uint8)
        cv2.line(m, top, bot, 1, 7)
        ext = (int(top[0] + (top[0] - bot[0]) * 0.15), int(top[1] + (top[1] - bot[1]) * 0.15))
        cv2.line(m, top, ext, 1, 5)
        m[:fy0 + 3, :] = 0
        m[fy1 - 1:, :] = 0
        arr = inpaint(arr, m, 5)
    # ---- switches: every body unlit, glow spill cleared
    out_body = blank_body(to_np(src), SWITCHES["BtnEqOut"], lit=False)
    img = Image.fromarray(arr).convert("RGBA")
    for name, (x0, y0, x1, y1) in SWITCHES.items():
        b = out_body.resize((x1 - x0 + 1, y1 - y0 + 1), Image.LANCZOS)
        img.alpha_composite(b, (x0, y0))
    arr = to_np(img)
    for tx0, ty0, tx1, ty1 in TRAYS:
        sub = arr[ty0:ty1, tx0:tx1].astype(int)
        cyan = ((sub[..., 2] - sub[..., 0]) > 28) & (sub[..., 1] > sub[..., 0] + 15)
        m = np.zeros(arr.shape[:2], np.uint8)
        m[ty0:ty1, tx0:tx1] = cyan
        for x0, y0, x1, y1 in SWITCHES.values():
            m[y0 + 3:y1 - 2, x0 + 3:x1 - 2] = 0
        arr = inpaint(arr, cv2.dilate(m, np.ones((3, 3), np.uint8)), 4)
    # master bypass: the lit button and its glow leave the plate (both states are sprites)
    mx0, my0, mx1, my1 = MASTER
    m = np.zeros(arr.shape[:2], np.uint8)
    sub = arr[my0 - 14:my1 + 14, mx0 - 14:mx1 + 14].astype(int)
    m[my0 - 14:my1 + 14, mx0 - 14:mx1 + 14] = ((sub[..., 2] - sub[..., 0]) > 25).astype(np.uint8)
    arr = inpaint(arr, cv2.dilate(m, np.ones((3, 3), np.uint8)), 4)
    img = Image.fromarray(arr).convert("RGBA")
    # ---- art fixes
    flat = condensed_text("FLAT", 15, A.LABEL_RGB, squeeze=0.8)
    paste_center(img, flat, (FLAT_ICON[0] + FLAT_ICON[2]) / 2, (FLAT_ICON[1] + FLAT_ICON[3]) / 2)
    return img


def blank_body(arr, rect, lit):
    """A switch body with its printed label removed."""
    x0, y0, x1, y1 = rect
    body = arr[y0:y1 + 1, x0:x1 + 1].copy()
    h, w = body.shape[:2]
    inner = (10, 12, w - 10, h - 12)
    m = np.zeros((h, w), np.uint8)
    sub = body[inner[1]:inner[3], inner[0]:inner[2]].astype(int)
    if lit:
        m[inner[1]:inner[3], inner[0]:inner[2]] = (sub[..., 1] > 90).astype(np.uint8)
    else:
        m[inner[1]:inner[3], inner[0]:inner[2]] = (sub.max(axis=2) > 80).astype(np.uint8)
    m = cv2.dilate(m, np.ones((5, 5), np.uint8))
    body = cv2.inpaint(body, m * 255, 5, cv2.INPAINT_TELEA)
    return Image.fromarray(body).convert("RGBA")


def switch_sprites(src, name, label):
    arr = to_np(src)
    x0, y0, x1, y1 = SWITCHES[name]
    w, h = x1 - x0 + 1, y1 - y0 + 1
    pad = 10
    unlit = blank_body(arr, SWITCHES["BtnEqOut"], lit=False).resize((w, h), Image.LANCZOS)
    lit = blank_body(arr, SWITCHES["BtnEqIn"], lit=True).resize((w, h), Image.LANCZOS)
    px = 22 if len(label) <= 2 else 19
    frames = []
    for on in (False, True):
        f = Image.new("RGBA", (w + 2 * pad, h + 2 * pad), (0, 0, 0, 0))
        if on:
            halo = Image.new("L", f.size, 0)
            ImageDraw.Draw(halo).rounded_rectangle((pad - 1, pad - 1, pad + w, pad + h), 8, fill=200)
            halo = halo.filter(ImageFilter.GaussianBlur(5))
            hl = Image.new("RGBA", f.size, (0, 220, 255, 0))
            hl.putalpha(halo.point(lambda v: v * 3 // 5))
            f.alpha_composite(hl)
            f.alpha_composite(lit, (pad, pad))
            t = condensed_text(label, px, (40, 245, 255), glow=(0, 200, 255), glow_px=3)
        else:
            f.alpha_composite(unlit, (pad, pad))
            t = condensed_text(label, px, (226, 229, 233))
        paste_center(f, t, pad + w / 2, pad + h / 2 + 1)
        frames.append(f)
    return frames, pad


def master_sprites(src):
    x0, y0, x1, y1 = MASTER
    pad = 12
    crop = src.crop((x0 - pad, y0 - pad, x1 + pad + 1, y1 + pad + 1)).convert("RGBA")
    a = np.asarray(crop).astype(np.float32)
    w, h = crop.size
    # alpha: the button body (rounded rect) is opaque; outside it only the cyan glow is kept
    body = Image.new("L", (w, h), 0)
    ImageDraw.Draw(body).rounded_rectangle((pad - 2, pad - 2, w - pad + 1, h - pad + 1), 9, fill=255)
    bodyA = np.asarray(body.filter(ImageFilter.GaussianBlur(1)), np.float32) / 255.0
    glow = np.clip((a[..., 2] - a[..., 0] - 20) / 120.0, 0, 1)
    alpha = np.maximum(bodyA, glow * (1 - bodyA))
    lit = a.copy()
    lit[..., 3] = alpha * 255
    # dark version: cyan parts -> dim titanium grey, glow removed
    dark = a.copy()
    cyanness = np.clip((a[..., 2] - a[..., 0]) / 200.0, 0, 1)
    lum = a[..., :3].mean(axis=2)
    for i, tgt in enumerate((92, 98, 108)):
        dark[..., i] = a[..., i] * (1 - cyanness) + (tgt * 0.55 + lum * 0.15) * cyanness
    dark[..., :3] *= 0.85
    dark[..., 3] = bodyA * 255
    return [Image.fromarray(np.clip(dark, 0, 255).astype(np.uint8), "RGBA"), Image.fromarray(np.clip(lit, 0, 255).astype(np.uint8), "RGBA")], pad


def fader_cap(src):
    # the 125 Hz cap, metal only (no fill, no side tabs)
    x0, y0, x1, y1 = 402, 361, 441, 415
    cap = to_np(src)[y0:y1, x0:x1].astype(np.float32)
    lum = cap.mean(axis=2, keepdims=True)
    cap = np.repeat(lum, 3, axis=2) * np.array([0.98, 1.0, 1.03])  # remove the cyan spill, keep a cool steel tint
    h, w = cap.shape[:2]
    pad = 6
    out = Image.new("RGBA", (w + 2 * pad, h + 2 * pad + 4), (0, 0, 0, 0))
    m = Image.new("L", (w, h), 0)
    ImageDraw.Draw(m).rounded_rectangle((0, 0, w - 1, h - 1), 6, fill=255)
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


def knob_strip(src, frames=128, sweep=135.0):
    cx, cy = KNOB_C
    R = KNOB_R
    box = (cx - R - 4, cy - R - 4, cx + R + 5, cy + R + 5)
    cap = to_np(src.crop(box))
    # remove the painted pointer from the cap (the cap itself does not turn)
    sub = cap.astype(int)
    m = (((sub[..., 2] - sub[..., 0]) > 40) & (sub[..., 1] > 80)).astype(np.uint8)
    m = cv2.dilate(m, np.ones((5, 5), np.uint8))
    cap = cv2.inpaint(cap, m * 255, 4, cv2.INPAINT_TELEA)
    size = cap.shape[0]
    capi = Image.fromarray(cap).convert("RGBA")
    capi.putalpha(A.circle_mask(size, R + 3, feather=1.5))
    strip = Image.new("RGBA", (size, size * frames), (0, 0, 0, 0))
    c = size / 2
    for i in range(frames):
        ang = np.radians(-sweep + 2 * sweep * i / (frames - 1))
        fr = capi.copy()

        def draw(d, s, ang=ang):
            sx, sy = np.sin(ang), -np.cos(ang)
            p0 = (c * s + sx * POINTER_R0 * s, c * s + sy * POINTER_R0 * s)
            p1 = (c * s + sx * (POINTER_R1 - 3) * s, c * s + sy * (POINTER_R1 - 3) * s)
            d.line((p0, p1), fill=(0, 225, 255, 255), width=int(4.2 * s))
        ptr = supersampled((size, size), draw)
        glow = ptr.split()[3].filter(ImageFilter.GaussianBlur(3))
        gl = Image.new("RGBA", (size, size), (0, 200, 255, 0))
        gl.putalpha(glow.point(lambda v: v * 4 // 5))
        fr.alpha_composite(gl)
        fr.alpha_composite(ptr)
        strip.alpha_composite(fr, (0, size * i))
    return strip, size


def scaled(img, f=S):
    return img.resize((max(1, round(img.size[0] * f)), max(1, round(img.size[1] * f))), Image.LANCZOS)


def ed(v):
    return v * S


def main():
    preview = sys.argv[sys.argv.index("--preview") + 1] if "--preview" in sys.argv else None
    os.makedirs(OUT, exist_ok=True)
    src = Image.open(SRC).convert("RGBA")
    W, H = round(src.size[0] * S), round(src.size[1] * S)
    bg = build_background(src)
    bgs = bg.resize((W, H), Image.LANCZOS).convert("RGB")
    bgs.save(os.path.join(OUT, "graphicforge_bg.png"), optimize=True)

    items = []
    cap, cap_pad = fader_cap(src)
    caps = scaled(cap)
    caps.save(os.path.join(OUT, "fader_cap.png"), optimize=True)
    for i, c in enumerate(BAND_X):
        # control rect: slot column, from the +12 row to the -12 row plus room for the cap
        x0 = ed(c) - caps.size[0] / 2
        items.append(("Fader%d" % i, x0, ed(SLOT_TOP - 12), caps.size[0], ed(SLOT_BOTTOM + 14) - ed(SLOT_TOP - 12)))
        x0, y0, x1, y1 = READOUT[i]
        items.append(("Readout%d" % i, ed(x0), ed(y0), ed(x1 - x0), ed(y1 - y0)))
    knob, ksize = knob_strip(src)
    kpx = round(ksize * S)
    strip = Image.new("RGBA", (kpx, kpx * 128), (0, 0, 0, 0))
    for i in range(128):
        strip.alpha_composite(knob.crop((0, ksize * i, ksize, ksize * (i + 1))).resize((kpx, kpx), Image.LANCZOS), (0, kpx * i))
    strip.save(os.path.join(OUT, "output_knob.png"), optimize=True)
    items.append(("KnobOutput", ed(KNOB_C[0]) - kpx / 2, ed(KNOB_C[1]) - kpx / 2, kpx, kpx))
    x0, y0, x1, y1 = OUT_BOX
    items.append(("OutputReadout", ed(x0), ed(y0), ed(x1 - x0), ed(y1 - y0)))
    x0, y0, x1, y1 = TRIM_BOX
    items.append(("TrimReadout", ed(x0), ed(y0), ed(x1 - x0), ed(y1 - y0)))

    for name, label in LABELS.items():
        frames, pad = switch_sprites(src, name, label)
        fs = [scaled(f) for f in frames]
        A.vstrip(fs).save(os.path.join(OUT, "btn_%s.png" % name[3:].lower()), optimize=True)
        x0, y0, x1, y1 = SWITCHES[name]
        items.append((name, ed(x0 - pad), ed(y0 - pad), fs[0].size[0], fs[0].size[1]))
    mframes, mpad = master_sprites(src)
    ms = [scaled(f) for f in mframes]
    A.vstrip(ms).save(os.path.join(OUT, "btn_master.png"), optimize=True)
    items.append(("BtnMaster", ed(MASTER[0] - mpad), ed(MASTER[1] - mpad), ms[0].size[0], ms[0].size[1]))

    for name, (x0, y0, x1, y1) in HOTSPOTS.items():
        items.append((name, ed(x0), ed(y0), ed(x1 - x0), ed(y1 - y0)))
    for i, ((fx0, fy0, fx1, fy1), _, _) in enumerate(VU):
        items.append(("VuFace%d" % i, ed(fx0), ed(fy0), ed(fx1 - fx0), ed(fy1 - fy0)))
    A.write_layout_header(LAYOUT, "hem::gforge::layout", items, (W, H))
    # extra constants the editor needs (fader scale rows, VU pivots and printed dB angles)
    with open(LAYOUT, "a", newline="\n") as fh:
        fh.write("\nnamespace hem::gforge::layout {\n")
        fh.write("inline constexpr double kCapPad = %.3f;          // transparent shadow margin around the cap sprite\n" % (cap_pad * S))
        fh.write("inline constexpr double kYPlus12 = %.3f, kY0 = %.3f, kYMinus12 = %.3f; // printed tick rows\n" % (ed(Y_P12), ed(Y_0), ed(Y_M12)))
        fh.write("inline constexpr double kSlotTop = %.3f, kSlotBottom = %.3f;\n" % (ed(SLOT_TOP), ed(SLOT_BOTTOM)))
        fh.write("inline constexpr double kBandX[10] = {%s};\n" % ", ".join("%.3f" % ed(c) for c in BAND_X))
        fh.write("inline constexpr double kVuPivotX[2] = {%.3f, %.3f}, kVuPivotY = %.3f, kVuNeedleLen = %.3f;\n" % (ed(1186), ed(1377.5), ed(893), ed(124)))
        fh.write("// printed dBFS marks (-70 = rest, -60, -40, -20, -6, 0, +3) and their needle angles (deg from vertical), per meter\n")
        fh.write("inline constexpr double kVuDb[7] = {-70, -60, -40, -20, -6, 0, 3};\n")
        fh.write("inline constexpr double kVuDeg[2][7] = {{-34.0, -30.7, -15.2, 0.0, 16.1, 28.0, 34.0}, {-34.0, -30.3, -14.9, 0.0, 18.7, 28.0, 34.0}};\n")
        fh.write("inline constexpr double kKnobSweepDeg = 130.0;\n")
        fh.write("} // namespace hem::gforge::layout\n")

    if preview:
        pv = bgs.convert("RGBA")
        lay = {n: (x, y, w, h) for n, x, y, w, h in items}
        demo = [3, 2, 0, -2, -3, -1, 1, 3, 2, 1]
        for i in range(10):
            x, y, w, h = lay["Fader%d" % i]
            yv = ed(Y_0 - demo[i] * ((Y_0 - Y_P12) if demo[i] > 0 else (Y_M12 - Y_0)) / 12.0)
            pv.alpha_composite(caps, (int(round(x)), int(round(yv - caps.size[1] / 2))))
        x, y, w, h = lay["KnobOutput"]
        pv.alpha_composite(strip.crop((0, kpx * 64, kpx, kpx * 65)), (int(round(x)), int(round(y))))
        for name in LABELS:
            x, y, w, h = lay[name]
            on = name in ("BtnEqIn", "BtnAnalogOff", "BtnPolL")
            fr = Image.open(os.path.join(OUT, "btn_%s.png" % name[3:].lower()))
            pv.alpha_composite(fr.crop((0, h if on else 0, w, 2 * h if on else h)), (int(round(x)), int(round(y))))
        x, y, w, h = lay["BtnMaster"]
        pv.alpha_composite(ms[1], (int(round(x)), int(round(y))))
        pv.save(preview)
    print("graphicforge assets written:", W, "x", H)


if __name__ == "__main__":
    main()

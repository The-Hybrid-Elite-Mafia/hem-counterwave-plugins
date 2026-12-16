#!/usr/bin/env python3
# HEM CounterWave Plugins - shared faceplate art helpers (build-time only, never shipped).
# Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#
# Cuts Steve's faceplate art (art/faceplates, made with ChatGPT) into plugin resources:
#   - chroma-keys the parts on the green "controls sheet" pictures
#   - crops the empty plate to the rack panel and covers baked-in fake screens / meters / wrong labels
#   - writes knob filmstrips, slider handles, toggle and button sprites
# Rule from Steve: fix art flaws in code here, never send the art back to ChatGPT.
import math
import os

from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART = os.path.join(ROOT, "art", "faceplates")
FONT_BOLD = None
for cand in ("/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
             "C:/Windows/Fonts/arialbd.ttf",
             "/Library/Fonts/Arial Bold.ttf"):
    if os.path.exists(cand):
        FONT_BOLD = cand
        break

LABEL_RGB = (196, 201, 208)     # light grey engraved label colour measured on the plates
GLASS_RGB = (11, 13, 16)        # HEM obsidian #0B0D10
CYAN = (0, 240, 255)
AMBER = (255, 140, 0)


def art(name):
    return Image.open(os.path.join(ART, name)).convert("RGBA")


def chroma_key(img):
    """Green-screen key with despill. Returns RGBA."""
    px = img.convert("RGBA").load()
    w, h = img.size
    out = Image.new("RGBA", (w, h))
    po = out.load()
    for y in range(h):
        for x in range(w):
            r, g, b, _ = px[x, y]
            m = max(r, b)
            green = g - m
            if green > 90:
                a = 0
            elif green > 25:
                a = int(255 * (90 - green) / 65)
            else:
                a = 255
            if g > m:
                g = m + (g - m) // 6  # despill
            po[x, y] = (r, g, b, a)
    return out


def circle_mask(size, radius, feather=1.5):
    m = Image.new("L", (size * 4, size * 4), 0)
    d = ImageDraw.Draw(m)
    c = size * 2
    d.ellipse((c - radius * 4, c - radius * 4, c + radius * 4, c + radius * 4), fill=255)
    m = m.resize((size, size), Image.LANCZOS)
    if feather > 0:
        m = m.filter(ImageFilter.GaussianBlur(feather / 2))
    return m


def knob_filmstrip(sheet, centre, cap_radius, out_size, frames=128, start_deg=-135.0, end_deg=135.0):
    """Rotates the knob cap (indicator at 12 o'clock in the art) from start to end. Vertical strip."""
    cx, cy = centre
    r = cap_radius
    box = (cx - r - 4, cy - r - 4, cx + r + 4, cy + r + 4)
    cap = sheet.crop(box).convert("RGBA")
    size = cap.size[0]
    mask = circle_mask(size, r)
    cap.putalpha(mask)
    strip = Image.new("RGBA", (out_size, out_size * frames), (0, 0, 0, 0))
    big = 4
    for i in range(frames):
        ang = start_deg + (end_deg - start_deg) * i / (frames - 1)
        c = cap.resize((size * big // 2, size * big // 2), Image.LANCZOS)
        c = c.rotate(-ang, resample=Image.BICUBIC)
        c = c.resize((out_size, out_size), Image.LANCZOS)
        strip.alpha_composite(c, (0, out_size * i))
    return strip


def keyed_sprite(sheet, centre, half_w, half_h, out_w, out_h):
    cx, cy = centre
    s = sheet.crop((cx - half_w, cy - half_h, cx + half_w, cy + half_h))
    s = chroma_key(s)
    return s.resize((out_w, out_h), Image.LANCZOS)


def darken(img, factor):
    r, g, b, a = img.split()
    r = r.point(lambda v: int(v * factor))
    g = g.point(lambda v: int(v * factor))
    b = b.point(lambda v: int(v * factor))
    return Image.merge("RGBA", (r, g, b, a))


def vstrip(frames):
    w, h = frames[0].size
    out = Image.new("RGBA", (w, h * len(frames)), (0, 0, 0, 0))
    for i, f in enumerate(frames):
        out.alpha_composite(f, (0, h * i))
    return out


def font(px):
    return ImageFont.truetype(FONT_BOLD, px) if FONT_BOLD else ImageFont.load_default()


def text_centered(img, xy, text, px, rgb=LABEL_RGB, squeeze=0.88, glow=None):
    """Draws engraved-style label text centred on xy, horizontally squeezed like the plate's condensed font."""
    f = font(px * 3)
    tmp = Image.new("L", (1, 1))
    d = ImageDraw.Draw(tmp)
    l, t, r, b = d.textbbox((0, 0), text, font=f)
    w, h = r - l, b - t
    layer = Image.new("L", (w + 12, h + 12), 0)
    ImageDraw.Draw(layer).text((6 - l, 6 - t), text, font=f, fill=255)
    tw = max(1, int((w + 12) * squeeze / 3))
    th = max(1, int((h + 12) / 3))
    layer = layer.resize((tw, th), Image.LANCZOS)
    x = int(xy[0] - tw / 2)
    y = int(xy[1] - th / 2)
    if glow:
        g = layer.filter(ImageFilter.GaussianBlur(3))
        col = Image.new("RGBA", g.size, glow + (0,))
        col.putalpha(g)
        img.alpha_composite(col, (x, y))
    col = Image.new("RGBA", layer.size, rgb + (0,))
    col.putalpha(layer)
    img.alpha_composite(col, (x, y))


def cover(img, box, sample_from=None, radius=4):
    """Paints over a baked-in area with the plate's own surrounding colour (sampled) so it blends in."""
    x0, y0, x1, y1 = [int(v) for v in box]
    if sample_from is not None:
        sx0, sy0, sx1, sy1 = [int(v) for v in sample_from]
        patch = img.crop((sx0, sy0, sx1, sy1)).convert("RGB").resize((1, 1), Image.BOX)
        rgb = patch.getpixel((0, 0))
    else:
        rgb = GLASS_RGB
    layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    d.rounded_rectangle((x0, y0, x1, y1), radius=radius, fill=rgb + (255,))
    layer = layer.filter(ImageFilter.GaussianBlur(1.2))
    img.alpha_composite(layer)
    return rgb


def patch_from(img, box, dy, feather=4):
    """Covers 'box' with the plate's own texture copied from 'dy' pixels above/below, with feathered edges,
    so a removed label leaves no visible box."""
    x0, y0, x1, y1 = [int(v) for v in box]
    src = img.crop((x0, y0 + dy, x1, y1 + dy))
    m = Image.new("L", src.size, 0)
    ImageDraw.Draw(m).rectangle((feather, feather, src.size[0] - feather - 1, src.size[1] - feather - 1), fill=255)
    m = m.filter(ImageFilter.GaussianBlur(feather / 1.5))
    src.putalpha(m)
    img.alpha_composite(src, (x0, y0))


def inpaint_rows(img, box, feather=3):
    """Removes a label: every row of 'box' is refilled by blending the plate pixels just left and right of it
    (smooth glass), with a little grain so it matches the surrounding texture."""
    import random
    x0, y0, x1, y1 = [int(v) for v in box]
    px = img.load()
    rnd = random.Random(x0 * 7919 + y0)
    w = x1 - x0
    patch = Image.new("RGBA", (w, y1 - y0))
    pp = patch.load()
    for y in range(y0, y1):
        L = [px[x0 - k, y] for k in range(2, 6)]
        R = [px[x1 + k, y] for k in range(2, 6)]
        l = [sum(c[i] for c in L) / 4 for i in range(3)]
        r = [sum(c[i] for c in R) / 4 for i in range(3)]
        for x in range(w):
            t = x / max(1, w - 1)
            g = rnd.uniform(-1.5, 1.5)
            pp[x, y - y0] = tuple(int(max(0, min(255, l[i] * (1 - t) + r[i] * t + g))) for i in range(3)) + (255,)
    m = Image.new("L", patch.size, 0)
    ImageDraw.Draw(m).rectangle((feather, feather, patch.size[0] - feather - 1, patch.size[1] - feather - 1), fill=255)
    m = m.filter(ImageFilter.GaussianBlur(feather / 1.5))
    patch.putalpha(m)
    img.alpha_composite(patch, (x0, y0))


def write_layout_header(path, namespace, items, size):
    """items: list of (name, x, y, w, h) in editor pixels."""
    with open(path, "w", newline="\n") as fh:
        fh.write("// GENERATED by tools/make_*_assets.py from Steve's faceplate art. Do not edit by hand.\n")
        fh.write("// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.\n")
        fh.write("#pragma once\n\nnamespace %s {\n" % namespace)
        fh.write("struct Rect { int x, y, w, h; };\n")
        fh.write("inline constexpr int kEditorW = %d;\ninline constexpr int kEditorH = %d;\n" % size)
        for name, x, y, w, h in items:
            fh.write("inline constexpr Rect k%s{%d, %d, %d, %d};\n" % (name, round(x), round(y), round(w), round(h)))
        fh.write("} // namespace %s\n" % namespace)


def flatten_glare(img, box, corner_radius=12, feather=3, step=4, window=3, blur=2.0):
    """Evens out the glass inside `box` (x0, y0, x1, y1) so it is one colour everywhere, like the middle.

    The plate art has a white glare (left corner) and a lighter right side baked in. The slowly varying background
    level is estimated (minimum over a ~window*step px neighbourhood, then blurred, so labels, knobs and screws do not
    count), and everything brighter than the plate's own middle tone is pulled down by that difference. Details keep
    their contrast; only the glare under them is removed. Works in place on an RGB image.
    """
    import numpy as np
    x0, y0, x1, y1 = [int(round(v)) for v in box]
    region = img.crop((x0, y0, x1, y1))
    w, h = region.size
    small = region.convert("L").resize((max(1, w // step), max(1, h // step)), Image.BILINEAR)
    small = small.filter(ImageFilter.MinFilter(window)).filter(ImageFilter.GaussianBlur(blur))
    bg = np.asarray(small.resize((w, h), Image.BICUBIC), dtype=np.float32)
    # the middle third of the plate is the colour Steve wants everywhere
    mid = bg[:, w // 3: 2 * w // 3]
    target = float(np.median(mid))
    offset = np.clip(bg - target, 0.0, None)
    mask_img = Image.new("L", (w, h), 0)
    ImageDraw.Draw(mask_img).rounded_rectangle((feather, feather, w - 1 - feather, h - 1 - feather), corner_radius, fill=255)
    mask = np.asarray(mask_img.filter(ImageFilter.GaussianBlur(feather)), dtype=np.float32) / 255.0
    px = np.asarray(region.convert("RGB"), dtype=np.float32)
    out = np.clip(px - (offset * mask)[:, :, None], 0.0, 255.0).astype(np.uint8)
    img.paste(Image.fromarray(out, "RGB"), (x0, y0))
    return target

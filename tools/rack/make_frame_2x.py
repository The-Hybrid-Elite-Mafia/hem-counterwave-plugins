#!/usr/bin/env python3
"""HEM Elite Rack - 2x frame + smoky glass, for sharp plates on 4K / 200 % screens.

  make_frame_2x.py <template.png> <out_dir>

Writes two layers (the plugin draws glass first, then the frame over it):
  rack_frame.png  3352 x 1878 RGBA: Steve's crown frame at 2x, the opening transparent (crown badge kept), with the
                  soft shadow the frame lip throws onto the glass baked in as translucent black.
  rack_glass.png  2956 x 1468 RGB: the opening's background: brushed gunmetal seen through smoked glass, with the
                  template's circuit board and chips faintly visible behind it (Steve: "leave a little bit of that
                  see-through glass ... where you can see the chips behind it"). Kept dark (#0B0D10..#161A20) so
                  every label and control on top stays readable. Taller plates cover-fit it (crop, never stretch).
The template is AI art at 1676 px: the frame is upscaled 2x (Lanczos + edge-aware sharpening); the glass, plate grain
and lip shadow are generated at the full 2x size.
"""
import sys, os
import numpy as np
import cv2

S = 2
GLASS = (100, 100, 1578, 834)          # glass box in the 1676x939 template (x0, y0, x1, y1)
GLASS_R = 14
BADGE = np.array([(748, 92), (748, 182), (840, 243), (932, 182), (932, 92), (840, 30)], np.int32)


def rounded_mask(h, w, box, r):
    m = np.zeros((h, w), np.uint8)
    x0, y0, x1, y1 = box
    cv2.rectangle(m, (x0 + r, y0), (x1 - r, y1), 255, -1)
    cv2.rectangle(m, (x0, y0 + r), (x1, y1 - r), 255, -1)
    for cx, cy in ((x0 + r, y0 + r), (x1 - r, y0 + r), (x0 + r, y1 - r), (x1 - r, y1 - r)):
        cv2.circle(m, (cx, cy), r, 255, -1, cv2.LINE_AA)
    return m


def upscale(img):
    up = cv2.resize(img, None, fx=S, fy=S, interpolation=cv2.INTER_LANCZOS4).astype(np.float32)
    # edge-aware sharpening: unsharp mask weighted by local edge strength (flat brushed areas keep their grain soft)
    blur = cv2.GaussianBlur(up, (0, 0), 1.6)
    g = cv2.cvtColor(np.clip(up, 0, 255).astype(np.uint8), cv2.COLOR_BGR2GRAY).astype(np.float32)
    edge = cv2.GaussianBlur(np.hypot(cv2.Sobel(g, cv2.CV_32F, 1, 0), cv2.Sobel(g, cv2.CV_32F, 0, 1)), (0, 0), 2)
    w = np.clip(edge / 60.0, 0, 1)[..., None]
    return np.clip(up + (up - blur) * (0.35 + 0.65 * w), 0, 255)


def plate(h, w, seed=7):
    """Brushed gunmetal: #161A20 centre falling to #0B0D10 at the edges, fine horizontal grain (BGR)."""
    rng = np.random.default_rng(seed)
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    nx, ny = (xx / w - 0.5) * 2, (yy / h - 0.5) * 2
    v = np.clip(1.0 - 0.55 * (nx ** 2) - 0.75 * (ny ** 2), 0, 1) ** 0.8
    base = np.array([16, 13, 11], np.float32) + v[..., None] * (np.array([32, 26, 22], np.float32) - [16, 13, 11])
    grain = rng.normal(0, 1, (h, w)).astype(np.float32)
    grain = cv2.GaussianBlur(grain, (0, 0), sigmaX=48, sigmaY=1.0) * 9.0
    return base + grain[..., None] * np.array([1.0, 1.0, 1.05], np.float32)


def deglare(region):
    """Take the glass glare and the brighter right side out (slow background above the middle tone pulled down)."""
    g = cv2.cvtColor(region.astype(np.uint8), cv2.COLOR_BGR2GRAY)
    small = cv2.resize(g, (g.shape[1] // 8, g.shape[0] // 8), interpolation=cv2.INTER_AREA)
    small = cv2.GaussianBlur(cv2.erode(small, np.ones((5, 5), np.uint8)), (0, 0), 3)
    bg = cv2.resize(small, (g.shape[1], g.shape[0]), interpolation=cv2.INTER_CUBIC).astype(np.float32)
    target = float(np.median(bg[:, bg.shape[1] // 3: 2 * bg.shape[1] // 3]))
    return np.clip(region - np.clip(bg - target, 0, None)[..., None], 0, 255)


def main(src_path, out_dir):
    src = cv2.imread(src_path, cv2.IMREAD_COLOR)
    h, w = src.shape[:2]
    H, W = h * S, w * S
    up = upscale(src)
    gx0, gy0, gx1, gy1 = [v * S for v in GLASS]
    opening = rounded_mask(H, W, (gx0, gy0, gx1, gy1), GLASS_R * S).astype(np.float32) / 255.0
    badge = np.zeros((H, W), np.uint8)
    cv2.fillPoly(badge, [BADGE * S], 255, cv2.LINE_AA)
    badge = cv2.dilate(badge, np.ones((9, 9), np.uint8)).astype(np.float32) / 255.0

    # ---- frame layer: opaque frame + badge, transparent opening carrying the lip shadow and the badge's shadow
    lip = cv2.GaussianBlur(1.0 - opening, (0, 0), 18) * opening            # dark band just inside the frame
    shadow = np.clip(lip * 2.2, 0, 1) * 0.85
    bsh = np.roll(cv2.GaussianBlur(badge, (0, 0), 20), 16, axis=0) * 0.7 * (1 - badge)
    shadow = np.clip(shadow + bsh, 0, 0.95)
    inner = rounded_mask(H, W, (gx0 + 6, gy0 + 6, gx1 - 6, gy1 - 6), (GLASS_R - 3) * S)
    bevel = cv2.subtract(inner, cv2.erode(inner, np.ones((5, 5), np.uint8))).astype(np.float32) / 255.0 * opening
    solid = np.clip((1.0 - opening) + badge, 0, 1)
    rgb = up * solid[..., None] + np.array([60, 48, 42], np.float32) * bevel[..., None] * (1 - solid[..., None])
    alpha = np.clip(solid + shadow * (1 - solid) + bevel * 0.6, 0, 1)
    # colour of semi-transparent shadow pixels is black (straight alpha)
    rgb = np.where(solid[..., None] > 0.5, rgb, rgb * (bevel[..., None] > 0))
    frame = np.dstack([np.clip(rgb, 0, 255), alpha * 255]).astype(np.uint8)
    cv2.imwrite(os.path.join(out_dir, "rack_frame.png"), frame, [cv2.IMWRITE_PNG_COMPRESSION, 9])

    # ---- glass layer: smoked glass over brushed plate, chips faintly behind
    chips = deglare(up[gy0:gy1, gx0:gx1].copy())
    gh, gw = chips.shape[:2]
    # fill the badge hole in the chips (the badge sits over the glass top) from the rows just below it
    bm = (badge[gy0:gy1, gx0:gx1] * 255).astype(np.uint8)
    # and the template glass's 4 screws (Steve: glass screws out)
    for sx, sy in ((122, 123), (1553, 123), (130, 812), (1548, 812)):
        cv2.circle(bm, ((sx - GLASS[0]) * S, (sy - GLASS[1]) * S), 19 * S, 255, -1)
    chips = cv2.inpaint(chips.astype(np.uint8), cv2.dilate(bm, np.ones((15, 15), np.uint8)), 7, cv2.INPAINT_TELEA).astype(np.float32)
    lum = cv2.cvtColor(chips.astype(np.uint8), cv2.COLOR_BGR2GRAY).astype(np.float32)
    grey = np.repeat(lum[..., None], 3, axis=2)
    tint = grey * 0.55 + chips * 0.45                                       # partly desaturated: neon traces stay hinted
    p = plate(gh, gw)
    k = float(os.environ.get("HEM_GLASS_SHOW", "0.42"))                     # how much of the board shows through
    glass = p * (1 - k) + tint * k * 0.85
    # a faint diagonal glass reflection, as on the template, kept very low so it never fights the labels
    yy, xx = np.mgrid[0:gh, 0:gw].astype(np.float32)
    band = np.exp(-(((xx / gw) - 0.18 - (yy / gh) * 0.25) / 0.06) ** 2) * 6.0
    glass = np.clip(glass + band[..., None], 0, 255)
    cv2.imwrite(os.path.join(out_dir, "rack_glass.png"), glass.astype(np.uint8), [cv2.IMWRITE_PNG_COMPRESSION, 9])


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])

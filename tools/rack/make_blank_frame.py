#!/usr/bin/env python3
"""HEM Elite Rack - blank frame from Steve's crown-frame template (art/rack/elite_frame_template.png).

Takes the glass and its 4 screws out, puts a clean brushed gunmetal plate in their place, keeps the metal frame,
light bars and crown badge, and can make the frame taller (the plain stretch of the side light bars is extended).

  make_blank_frame.py <template.png> <out.png> [height]
"""
import sys
import numpy as np
import cv2

GLASS = (100, 100, 1578, 834)          # glass box in the 1676x939 template (x0, y0, x1, y1)
GLASS_R = 14                            # its corner radius
BADGE = np.array([(748, 92), (748, 182), (840, 243), (932, 182), (932, 92), (840, 30)], np.int32)  # crown badge hexagon
STRETCH_ROWS = (500, 640)               # rows whose side frame is plain light bar: repeated to make the frame taller


def rounded_mask(h, w, box, r):
    m = np.zeros((h, w), np.uint8)
    x0, y0, x1, y1 = box
    cv2.rectangle(m, (x0 + r, y0), (x1 - r, y1), 255, -1)
    cv2.rectangle(m, (x0, y0 + r), (x1, y1 - r), 255, -1)
    for cx, cy in ((x0 + r, y0 + r), (x1 - r, y0 + r), (x0 + r, y1 - r), (x1 - r, y1 - r)):
        cv2.circle(m, (cx, cy), r, 255, -1, cv2.LINE_AA)
    return m


def plate(h, w, seed=7):
    """Brushed gunmetal: #161A20 centre falling to #0B0D10 at the edges, fine horizontal grain, faint vignette."""
    rng = np.random.default_rng(seed)
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    nx, ny = (xx / w - 0.5) * 2, (yy / h - 0.5) * 2
    v = np.clip(1.0 - 0.55 * (nx ** 2) - 0.75 * (ny ** 2), 0, 1) ** 0.8
    base = np.array([16, 13, 11], np.float32) + v[..., None] * (np.array([32, 26, 22], np.float32) - [16, 13, 11])
    grain = rng.normal(0, 1, (h, w)).astype(np.float32)
    grain = cv2.GaussianBlur(grain, (0, 0), sigmaX=24, sigmaY=0.6) * 9.0 + rng.normal(0, 1.0, (h, w)).astype(np.float32)
    out = base + grain[..., None] * np.array([1.0, 1.0, 1.05], np.float32)
    return np.clip(out, 0, 255)


def blank(src, height=None):
    img = src.astype(np.float32)
    h, w = img.shape[:2]
    m = rounded_mask(h, w, GLASS, GLASS_R).astype(np.float32) / 255.0
    badge = np.zeros((h, w), np.uint8)
    cv2.fillPoly(badge, [BADGE], 255, cv2.LINE_AA)
    badge = cv2.dilate(badge, np.ones((5, 5), np.uint8))
    p = plate(h, w)
    # inner shadow under the frame lip
    edge = cv2.GaussianBlur(1.0 - m, (0, 0), 9) * m
    p *= (1.0 - 0.85 * np.clip(edge * 2.2, 0, 1))[..., None]
    # titanium bevel line 3 px inside the opening
    inner = rounded_mask(h, w, (GLASS[0] + 3, GLASS[1] + 3, GLASS[2] - 3, GLASS[3] - 3), GLASS_R - 3)
    ring = cv2.subtract(inner, cv2.erode(inner, np.ones((3, 3), np.uint8)))
    p[ring > 0] = p[ring > 0] * 0.4 + np.array([60, 48, 42], np.float32) * 0.6
    # drop shadow of the badge on the new plate
    sh = cv2.GaussianBlur(badge.astype(np.float32) / 255.0, (0, 0), 10)
    sh = np.roll(sh, 8, axis=0)
    p *= (1.0 - 0.7 * sh)[..., None]
    bm = badge.astype(np.float32) / 255.0
    a = (m * (1.0 - bm))[..., None]
    out = img * (1 - a) + p * a
    out = np.clip(out, 0, 255).astype(np.uint8)
    if height and height > h:
        r0, r1 = STRETCH_ROWS
        extra = height - h
        band = out[r0:r1]
        tall = cv2.resize(band, (w, (r1 - r0) + extra), interpolation=cv2.INTER_LINEAR)
        out = np.vstack([out[:r0], tall, out[r1:]])
        # the plate inside the stretched band is redrawn so its grain is not stretched
        hh = out.shape[0]
        m2 = rounded_mask(hh, w, (GLASS[0], GLASS[1], GLASS[2], GLASS[3] + extra), GLASS_R).astype(np.float32) / 255
        p2 = plate(hh, w)
        e2 = cv2.GaussianBlur(1.0 - m2, (0, 0), 9) * m2
        p2 *= (1.0 - 0.85 * np.clip(e2 * 2.2, 0, 1))[..., None]
        core = np.zeros((hh, w), np.float32)
        core[r0:r0 + (r1 - r0) + extra, GLASS[0] + 30:GLASS[2] - 30] = 1.0
        core = cv2.GaussianBlur(core, (0, 0), 6) * m2
        out = (out * (1 - core[..., None]) + p2 * core[..., None]).astype(np.uint8)
    return out


if __name__ == "__main__":
    src = cv2.imread(sys.argv[1], cv2.IMREAD_COLOR)
    hgt = int(sys.argv[3]) if len(sys.argv) > 3 else None
    cv2.imwrite(sys.argv[2], blank(src, hgt))

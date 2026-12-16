#!/usr/bin/env python3
"""HEM Elite Rack - 3D knob body (static: the light stays put while the pointer turns, like a real knob under a lamp).

Black satin cap on a knurled gunmetal skirt, chrome rim, soft drop shadow. Pointer, scale and value arc are drawn live.
  make_knob.py <out.png> [size]
"""
import sys
import numpy as np
import cv2

S = int(sys.argv[2]) if len(sys.argv) > 2 else 256
ss = 3                                  # supersample
N = S * ss
yy, xx = np.mgrid[0:N, 0:N].astype(np.float32)
c = (N - 1) / 2.0
dx, dy = (xx - c) / (N / 2), (yy - c) / (N / 2)
r = np.sqrt(dx * dx + dy * dy)
ang = np.arctan2(dy, dx)

R_SHADOW, R_SKIRT, R_RIM, R_CAP = 0.98, 0.86, 0.70, 0.64
img = np.zeros((N, N, 4), np.float32)

# drop shadow (offset down)
sh = np.clip(1.0 - (np.sqrt(dx * dx + (dy - 0.06) ** 2) - (R_SKIRT - 0.02)) / 0.14, 0, 1) ** 2 * 0.75
img[..., 3] = sh
img[..., :3] = 0

def put(mask, rgb):
    a = np.clip(mask, 0, 1)[..., None]
    img[..., :3] = img[..., :3] * (1 - a) + rgb * a
    img[..., 3] = img[..., 3] * (1 - a[..., 0]) + a[..., 0]

# knurled skirt: 48 ridges, lit from the top-left
light = np.clip(-(dx * 0.45 + dy * 0.9), -1, 1)
ridge = 0.5 + 0.5 * np.cos(ang * 48)
skirt_shade = 38 + 22 * ridge + 30 * light * (0.5 + 0.5 * ridge)
side = np.clip((r - R_RIM) / (R_SKIRT - R_RIM), 0, 1)
skirt_shade *= 1.0 - 0.35 * side
skirt = np.stack([skirt_shade * 1.0, skirt_shade * 1.03, skirt_shade * 1.08], -1)
put(np.clip((R_SKIRT - r) * N / 2.0, 0, 1), skirt)

# chrome rim (bevel between skirt and cap)
rim_t = np.clip((r - R_CAP) / (R_RIM - R_CAP), 0, 1)
rim_light = 0.5 + 0.5 * np.cos(ang + np.pi * 0.62)          # bright at the top-left
rim = 70 + 150 * rim_light * (1 - rim_t) ** 0.7 + 20 * rim_t
put(np.clip((R_RIM - r) * N / 2.0, 0, 1), np.stack([rim, rim * 1.02, rim * 1.06], -1))

# satin black cap with a soft top highlight and a darker edge
cap_l = np.clip(1.0 - np.sqrt((dx + 0.18) ** 2 + (dy + 0.30) ** 2) / 0.75, 0, 1)
cap = 14 + 34 * cap_l ** 1.6 - 8 * np.clip(r / R_CAP, 0, 1) ** 4
rng = np.random.default_rng(3)
grain = cv2.GaussianBlur(rng.normal(0, 1, (N, N)).astype(np.float32), (0, 0), 1.2) * 1.6
cap = cap + grain
put(np.clip((R_CAP - r) * N / 2.0, 0, 1), np.stack([cap, cap * 1.03, cap * 1.10], -1))
# thin specular crescent on the cap's top edge
spec = np.clip(1 - np.abs(r - (R_CAP - 0.03)) / 0.02, 0, 1) * np.clip(-dy / R_CAP, 0, 1) ** 2 * 120
img[..., :3] += spec[..., None] * (r < R_CAP)[..., None]

out = cv2.resize(img, (S, S), interpolation=cv2.INTER_AREA)
bgra = np.dstack([np.clip(out[..., 2], 0, 255), np.clip(out[..., 1], 0, 255), np.clip(out[..., 0], 0, 255),
                  np.clip(out[..., 3] * 255, 0, 255)]).astype(np.uint8)
cv2.imwrite(sys.argv[1], bgra)

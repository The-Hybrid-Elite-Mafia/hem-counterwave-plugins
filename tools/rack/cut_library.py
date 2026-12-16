#!/usr/bin/env python3
"""HEM Elite Rack - cut Steve's component library (art/rack/library/*.png) into the parts the plates draw with.

Knobs: the static body (lighting stays put) with the baked pointer removed, plus the pointer on its own layer that the
plugin rotates. Faders: empty track + cap. Buttons / LEDs / toggles: lit and unlit states. Meters: VU / GR faces with
the baked needle removed (the plugin draws the live needle on the calibrated arc).
  cut_library.py <library dir> <out dir>
"""
import sys, os, math, json
import numpy as np
import cv2

LIB, OUT = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
os.makedirs(OUT, exist_ok=True)
meta = {}


def load(name, alpha=False):
    im = cv2.imread(os.path.join(LIB, name), cv2.IMREAD_UNCHANGED)
    if im.shape[2] == 3:
        im = np.dstack([im, np.full(im.shape[:2], 255, np.uint8)])
    return im.astype(np.float32)


def save(name, rgba):
    cv2.imwrite(os.path.join(OUT, name), np.clip(rgba, 0, 255).astype(np.uint8))


def rotate(img, cx, cy, deg):
    M = cv2.getRotationMatrix2D((cx, cy), deg, 1.0)
    return cv2.warpAffine(img, M, (img.shape[1], img.shape[0]), flags=cv2.INTER_CUBIC, borderMode=cv2.BORDER_REFLECT)


def angle_map(h, w, cx, cy):
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    dx, dy = xx - cx, yy - cy
    return np.sqrt(dx * dx + dy * dy), np.degrees(np.arctan2(dx, -dy))  # 0 deg = 12 o'clock, clockwise +


def knob(src, name, cx, cy, R, wedge, period, out=256, pointer_r=(0.0, 1.0)):
    """Cut one knob. `period` = rotation (deg) that maps the knob's ring pattern onto itself, used to fill the
    wedge where the baked pointer sits; the pointer layer = original minus filled body inside the wedge."""
    im = load(src)
    r, a = angle_map(im.shape[0], im.shape[1], cx, cy)
    filled = rotate(im, cx, cy, period)  # the ring as it looks one pattern step around
    w = np.clip((wedge - np.abs(a)) / 3.0, 0, 1)  # soft-edged wedge around 12 o'clock
    w *= ((r > pointer_r[0] * R) & (r < pointer_r[1] * R)).astype(np.float32)
    body = im * (1 - w[..., None]) + filled * w[..., None]
    # pointer: what the original has that the filled body does not (bright glow), only inside the wedge
    lum = lambda x: 0.299 * x[..., 2] + 0.587 * x[..., 1] + 0.114 * x[..., 0]
    d = np.clip((lum(im) - lum(body)) / 60.0, 0, 1) * w
    ptr = np.dstack([im[..., :3], d * 255])
    # round cut-out with a 2 px soft edge + soft drop shadow underneath
    m = np.clip((R - r) / 2.0, 0, 1)
    body[..., 3] = m * 255
    x0, y0 = int(round(cx - R * 1.12)), int(round(cy - R * 1.12))
    S = int(round(R * 2.24))
    def crop(x):
        pad = np.zeros((im.shape[0] + 2 * S, im.shape[1] + 2 * S, 4), np.float32)
        pad[S:S + im.shape[0], S:S + im.shape[1]] = x
        return pad[y0 + S:y0 + 2 * S, x0 + S:x0 + 2 * S]
    b, p = crop(body), crop(ptr)
    # shadow: blurred disc offset downwards, under the body
    sh = np.zeros((S, S), np.float32)
    cv2.circle(sh, (S // 2, int(S // 2 + R * 0.06)), int(R * 0.98), 1.0, -1)
    sh = cv2.GaussianBlur(sh, (0, 0), R * 0.06) * 0.7
    ba = b[..., 3:] / 255.0
    outa = ba + sh[..., None] * (1 - ba)
    rgb = np.where(outa > 0, b[..., :3] * ba / np.maximum(outa, 1e-6), 0)
    body_out = np.dstack([rgb, outa[..., 0] * 255])
    body_out = cv2.resize(body_out, (out, out), interpolation=cv2.INTER_AREA)
    p_out = cv2.resize(p, (out, out), interpolation=cv2.INTER_AREA)
    save(name + "_body.png", body_out)
    save(name + "_ptr.png", p_out)
    meta[name] = {"radius_frac": R / (S / 2.0) * 0.5}  # knob radius as a fraction of the image width


def chamfer_mask(h, w, c):
    m = np.ones((h, w), np.float32)
    pts = np.array([[c, 0], [w - 1 - c, 0], [w - 1, c], [w - 1, h - 1 - c], [w - 1 - c, h - 1], [c, h - 1], [0, h - 1 - c], [0, c]], np.int32)
    m = np.zeros((h, w), np.uint8)
    cv2.fillConvexPoly(m, pts, 255, lineType=cv2.LINE_AA)
    return m.astype(np.float32) / 255.0


def fader(src, name, frame, cap, shift, vertical, chamfer=12):
    """frame = (x0,y0,x1,y1) of the track; cap = (x0,y0,x1,y1) of the baked cap; shift = whole tick periods (px) to
    copy the track from to fill in behind the cap (along the travel axis, positive = from further along)."""
    im = load(src)
    fx0, fy0, fx1, fy1 = frame
    cx0, cy0, cx1, cy1 = cap
    # copy the track from `shift` px along, over the whole track width, feathered over F px at both ends so the
    # lighting gradient along the track leaves no seam
    F = 24
    filled = im.copy()
    if vertical:
        a0, a1 = cy0 - F, cy1 + F
        src = im[a0 - shift:a1 - shift, fx0:fx1]
        w = np.clip(np.minimum(np.arange(a0, a1) - a0, a1 - 1 - np.arange(a0, a1)) / F, 0, 1)[:, None, None]
        filled[a0:a1, fx0:fx1] = im[a0:a1, fx0:fx1] * (1 - w) + src * w
    else:
        a0, a1 = cx0 - F, cx1 + F
        src = im[fy0:fy1, a0 + shift:a1 + shift]
        w = np.clip(np.minimum(np.arange(a0, a1) - a0, a1 - 1 - np.arange(a0, a1)) / F, 0, 1)[None, :, None]
        filled[fy0:fy1, a0:a1] = im[fy0:fy1, a0:a1] * (1 - w) + src * w
    lum = lambda x: 0.299 * x[..., 2] + 0.587 * x[..., 1] + 0.114 * x[..., 0]
    diff = np.abs(im[..., :3] - filled[..., :3]).max(axis=2)
    m = np.zeros(im.shape[:2], np.float32)
    m[cy0:cy1, cx0:cx1] = 1.0
    capa = np.clip(diff / 25.0, 0, 1) * m
    # close small holes in the cap (flat metal can match the track by chance)
    k = cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (9, 9))
    capa = cv2.morphologyEx(capa, cv2.MORPH_CLOSE, k)
    capa = cv2.GaussianBlur(capa, (0, 0), 0.8) * m
    capimg = np.dstack([im[cy0:cy1, cx0:cx1, :3], capa[cy0:cy1, cx0:cx1] * 255])
    track = filled[fy0:fy1, fx0:fx1].copy()
    track[..., 3] = chamfer_mask(fy1 - fy0, fx1 - fx0, chamfer) * 255
    save(name + "_track.png", track)
    save(name + "_cap.png", capimg)
    meta[name] = {"track": [fx1 - fx0, fy1 - fy0], "cap": [cx1 - cx0, cy1 - cy0],
                  "cap_pos": [(cx0 + cx1) / 2 - fx0, (cy0 + cy1) / 2 - fy0]}


def meter_face(src, name, box, face, bright_face=True):
    """Cut a meter (bezel + lit face) and clean its face: the baked scale, numbers and needle are inpainted away (the
    art's numbers are not a real scale); the plugin draws a true scale and the live needle on it.
    box = bezel (x0,y0,x1,y1); face = inner face rect."""
    im = load(src)
    x0, y0, x1, y1 = box
    fx0, fy0, fx1, fy1 = face
    rgb = im[..., :3].astype(np.uint8).copy()
    m = np.zeros(im.shape[:2], np.uint8)
    sub = rgb[fy0:fy1, fx0:fx1].astype(np.float32)
    g = sub[..., 1]
    if bright_face:
        # ink = darker or redder than the glowing face around it
        bg = cv2.medianBlur(sub.astype(np.uint8), 31).astype(np.float32)
        ink = (g < bg[..., 1] - 28) | ((sub[..., 2] - g) > 110)
    else:
        lum = sub.mean(axis=2)
        bg = cv2.medianBlur(sub.astype(np.uint8), 31).astype(np.float32).mean(axis=2)
        ink = lum > bg + 30
    m[fy0:fy1, fx0:fx1] = ink.astype(np.uint8) * 255
    m = cv2.dilate(m, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (7, 7)))
    clean = cv2.inpaint(rgb, m, 9, cv2.INPAINT_TELEA)
    # a light blur on the cleaned face only, to hide inpaint streaks
    fb = cv2.GaussianBlur(clean[fy0:fy1, fx0:fx1], (0, 0), 3.0)
    mm = (cv2.GaussianBlur(m[fy0:fy1, fx0:fx1].astype(np.float32), (0, 0), 6) / 255.0)[..., None]
    clean[fy0:fy1, fx0:fx1] = (clean[fy0:fy1, fx0:fx1] * (1 - np.clip(mm * 2, 0, 1)) + fb * np.clip(mm * 2, 0, 1)).astype(np.uint8)
    out = np.dstack([clean.astype(np.float32), im[..., 3]])[y0:y1, x0:x1]
    a = out[..., 3]
    out[..., 3] = np.where(a > 200, 255, np.where(a < 40, 0, a))
    save(name + ".png", out)
    meta[name] = {"size": [x1 - x0, y1 - y0], "face": [fx0 - x0, fy0 - y0, fx1 - x0, fy1 - y0]}


def part(src, name, x, y, w, h, pad=2):
    """Cut an already-transparent part; harden the alpha so the library's coloured edge fringe goes away."""
    im = load(src)
    out = im[max(0, y - pad):y + h + pad, max(0, x - pad):x + w + pad].copy()
    a = out[..., 3]
    a = np.where(a < 140, 0, np.clip((a - 140) / (235 - 140), 0, 1) * 255)
    a = cv2.erode(a.astype(np.float32), np.ones((2, 2), np.uint8))
    out[..., 3] = cv2.GaussianBlur(a, (0, 0), 0.6)
    save(name + ".png", out)
    meta[name] = {"size": [out.shape[1], out.shape[0]]}


if __name__ == "__main__":
    knob("knobs.png", "knob_cyan", 177, 131, 119, 8, 30, 384)
    knob("knobs.png", "knob_amber", 440, 131, 119, 8, 30, 384)
    fader("faders_a.png", "fader_v_cyan", (48, 18, 197, 575), (83, 452, 167, 545), 117, True)
    fader("faders_a.png", "fader_v_amber", (258, 18, 407, 575), (293, 452, 377, 545), 117, True)
    fader("faders_a.png", "fader_h_cyan", (38, 612, 742, 718), (78, 612, 168, 722), 112, False)
    fader("faders_a.png", "fader_h_amber", (38, 742, 742, 848), (78, 742, 168, 852), 112, False)
    meter_face("meters_labeled.png", "vu_amber", (44, 12, 414, 234), (72, 62, 386, 202))
    meter_face("meters_labeled.png", "vu_cyan", (456, 12, 826, 234), (484, 62, 798, 202))
    meter_face("meters_labeled.png", "gr_amber", (44, 500, 414, 714), (72, 548, 386, 684))
    B = "buttons_toggles.png"
    for n, box in {"btn_cyan": (20, 503, 159, 156), "btn_amber": (212, 504, 158, 152), "btn_off": (403, 506, 152, 146),
                   "power_cyan": (16, 275, 210, 209), "power_amber": (242, 275, 214, 210), "power_off": (477, 276, 211, 209),
                   "led_cyan": (6, 680, 106, 104), "led_green": (135, 680, 105, 104), "led_amber": (264, 680, 106, 104),
                   "led_red": (393, 680, 106, 104), "led_off": (523, 680, 105, 104),
                   "play_cyan": (1141, 506, 147, 146), "pause_cyan": (1488, 506, 143, 145), "stop_amber": (1317, 506, 145, 145),
                   "toggle_cyan": (38, 14, 197, 240), "toggle_amber": (265, 14, 197, 240), "toggle_off": (492, 13, 197, 241),
                   "rocker_cyan": (1465, 44, 144, 208), "rocker_amber": (1651, 44, 143, 208), "rocker_off": (1830, 44, 146, 208)}.items():
        part(B, n, *box)
    # unlit LEDs in each colour: the lit lens darkened and its glow pulled in, so an off lamp still reads as its colour
    for c in ("cyan", "green", "amber", "red"):
        im = load(os.path.join(OUT, "led_" + c + ".png"))
        h, w = im.shape[:2]
        yy, xx = np.mgrid[0:h, 0:w]
        r = np.hypot(xx - (w - 1) / 2, yy - (h - 1) / 2) / (min(w, h) / 2)
        lens = np.clip((0.74 - r) / 0.06, 0, 1)[..., None]       # the coloured lens inside the chrome ring
        rgb = im[..., :3] * (1 - lens * 0.70)
        save("led_" + c + "_off.png", np.dstack([rgb, im[..., 3]]))
        meta["led_" + c + "_off"] = meta["led_" + c]
    with open(os.path.join(OUT, "ui_meta.json"), "w") as f:
        json.dump(meta, f, indent=1)

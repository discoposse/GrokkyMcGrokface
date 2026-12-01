#!/usr/bin/env python3
"""Render docs/welcome.gif, the animated hello at the top of the README.

usage: python3 tools/welcome/make_welcome.py [out.gif] [--frames DIR]
Needs Pillow and numpy. The face copies the geometry and palette in
firmware/include/face_style.h and face_render.h (full screen layout, excited state).
"""
import math, os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
ARGS = [a for a in sys.argv[1:] if not a.startswith("--")]
OUT = ARGS[0] if ARGS else os.path.join(ROOT, "docs", "welcome.gif")
FRAMES_DIR = sys.argv[sys.argv.index("--frames") + 1] if "--frames" in sys.argv else None

# palette from face_style.h
BG, PLATE, TRACK = (0x0B, 0x0C, 0x0F), (0x17, 0x19, 0x1E), (0x24, 0x27, 0x2D)
FG, DIM, TEXT, ACCENT = (0xEC, 0xE9, 0xE2), (0x74, 0x78, 0x80), (0xC8, 0xC5, 0xBE), (0x8F, 0xA8, 0xC4)

W, H, SS = 640, 360, 3          # output size and supersampling
FPS_MS = 40                      # 25 fps
TOTAL = 4.8                      # seconds, starts and ends on an empty frame so it loops clean
K = 1.00                         # device px (full layout) to output px

# face in device px, relative to the plate top left (full layout, FULL_SCALE 1.5)
PW, PH, PR = 268, 236, 54
EYE_CY, EYE_SP, EYE_W, EYE_H = 92, 96, 45, 69
MOUTH_CY = 166
HOME = (182, 180)               # plate centre on the output canvas

def mix(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(3))

def clamp01(x): return max(0.0, min(1.0, x))
def smooth(x): x = clamp01(x); return x * x * (3 - 2 * x)
def ease_out_back(x, s=1.9):
    x = clamp01(x) - 1; return 1 + x * x * ((s + 1) * x + s)
def ease_in_back(x, s=1.6):
    x = clamp01(x); return x * x * ((s + 1) * x - s)
def spring(t, amp=1.0, freq=2.6, damp=7.0):
    return 0.0 if t < 0 else amp * math.exp(-damp * t) * math.cos(2 * math.pi * freq * t)
def pop(t, dur=0.42):
    """0 -> overshoot -> 1 springy scale"""
    if t <= 0: return 0.0
    if t >= dur * 2.2: return 1.0
    return 1 - math.exp(-9 * t) * math.cos(2 * math.pi * 1.9 * t)

def font(size, bold=True):
    names = ["Manrope-ExtraBold.ttf" if bold else "Manrope-Bold.ttf", "DejaVuSans-Bold.ttf"]
    dirs = [os.path.expanduser("~/.local/share/fonts/manrope-static"), "/usr/share/fonts/truetype/dejavu", ""]
    for n in names:
        for d in dirs:
            try: return ImageFont.truetype(os.path.join(d, n) if d else n, size)
            except OSError: pass
    return ImageFont.load_default()

F_HI = font(80 * SS)
F_NAME = font(28 * SS, bold=False)

# ------------------------------------------------------------------ face layer
def thick_line(d, x0, y0, x1, y1, w, col):
    d.line([(x0, y0), (x1, y1)], fill=col, width=int(w))
    r = w / 2
    for x, y in ((x0, y0), (x1, y1)): d.ellipse([x - r, y - r, x + r, y + r], fill=col)

def thick_arc(d, cx, cy, r, a0, a1, w, col):
    n = 40
    for i in range(n + 1):
        a = math.radians(a0 + (a1 - a0) * i / n)
        x, y = cx + r * math.cos(a), cy + r * math.sin(a)
        d.ellipse([x - w / 2, y - w / 2, x + w / 2, y + w / 2], fill=col)

def face_layer(p, alpha=255):
    """p: dict of pose values. Returns RGBA at SS scale, plate sized plus margin."""
    s = K * SS
    m = int(20 * s)
    img = Image.new("RGBA", (int(PW * s) + 2 * m, int(PH * s) + 2 * m), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle([m, m, m + PW * s, m + PH * s], radius=PR * s, fill=PLATE + (alpha,))
    cx = m + (PW / 2 + p["dx"]) * s
    for i, side in enumerate((-1, 1)):
        x = cx + side * EYE_SP / 2 * s
        yy = m + (EYE_CY + p["dy"]) * s
        w = EYE_W * p["ew"] * s
        h = EYE_H * p["eh"] * s
        if p["happy"] > 0.5:
            # happy squint, firmware EK_HAPPY arc
            thick_arc(d, x, yy + EYE_H * 0.25 * s, EYE_W * 0.75 * p["ew"] * s, 200, 340, 9 * s, FG + (alpha,))
            top = yy - EYE_H * 0.3 * s
        else:
            hb = h * p["blink"]
            d.rounded_rectangle([x - w / 2, yy - hb / 2, x + w / 2, yy + hb / 2], radius=min(w, hb) / 2, fill=FG + (alpha,))
            if hb > EYE_H * s * 0.6:
                gx = p["look"] * s
                r1, r2 = max(2, w * 0.17), max(1, w * 0.07)
                c1 = (x + w * 0.18 + gx, yy - hb * 0.2); c2 = (x - w * 0.12 + gx, yy + hb * 0.05)
                d.ellipse([c1[0] - r1, c1[1] - r1, c1[0] + r1, c1[1] + r1], fill=PLATE + (alpha,))
                d.ellipse([c2[0] - r2, c2[1] - r2, c2[0] + r2, c2[1] + r2], fill=PLATE + (alpha,))
            top = yy - h / 2
        # brow: short thick bar, inner end a touch higher (browTilt -2)
        by = top + p["brow"][i] * s
        bw = EYE_W * 0.62 * s
        tilt = p["btilt"][i] * s
        inx, outx = x - side * bw, x + side * bw
        thick_line(d, inx, by + tilt / 2, outx, by - tilt / 2, 7 * s, FG + (alpha,))
    # open smile, firmware MK_BIG with mouthOpen > 1.05
    mx = m + (PW / 2 + p["dx"] * 0.5) * s
    my = m + (MOUTH_CY + p["dy"] * 0.4) * s
    rr = 20 * 1.5 * 0.9 * p["mouth"] * s
    cy0 = my - 21 * s
    d.pieslice([mx - rr, cy0 - rr, mx + rr, cy0 + rr], 0, 180, fill=ACCENT + (alpha,))
    return img, m

def h_blur(img, px):
    """horizontal motion blur of an RGBA image, px at SS scale"""
    n = int(px)
    if n < 2: return img
    a = np.asarray(img).astype(np.float32)
    pre = a[..., :3] * (a[..., 3:4] / 255.0)
    k = np.ones(n, np.float32) / n
    out = np.empty_like(a)
    for c in range(3): out[..., c] = np.apply_along_axis(lambda r: np.convolve(r, k, "same"), 1, pre[..., c])
    out[..., 3] = np.apply_along_axis(lambda r: np.convolve(r, k, "same"), 1, a[..., 3])
    al = np.maximum(out[..., 3:4], 1e-3) / 255.0
    out[..., :3] = np.where(out[..., 3:4] > 0.5, out[..., :3] / al, 0)
    return Image.fromarray(np.clip(out, 0, 255).astype(np.uint8), "RGBA")

def place(canvas, layer, m, cx, cy, sx, sy, blur=0):
    w, h = layer.size
    nw, nh = max(2, int(w * sx)), max(2, int(h * sy))
    lay = layer.resize((nw, nh), Image.LANCZOS)
    if blur: lay = h_blur(lay, blur)
    canvas.alpha_composite(lay, (int(cx * SS - nw / 2), int(cy * SS - nh / 2)))

# ------------------------------------------------------------------ timeline
T_IN0, T_IN1 = 0.10, 0.50        # whoosh in
T_HAPPY0, T_HAPPY1 = 1.05, 1.75  # ^^ squint while saying hi
T_BUB = 1.00                     # bubble pops
T_NAME = 1.30                    # name line pops
T_BLINK = 2.75
T_WIG = 3.15                     # second brow wiggle
T_BUB_OUT = 4.00
T_OUT0, T_OUT1 = 4.20, 4.55      # whoosh out to the right

def face_x(t):
    tx = HOME[0]
    if t < T_IN0: return -260.0
    if t < T_IN1: return -260 + (tx + 260) * ease_out_back((t - T_IN0) / (T_IN1 - T_IN0), 1.4)
    if t < T_OUT0: return tx
    if t < T_OUT1:
        u = (t - T_OUT0) / (T_OUT1 - T_OUT0)
        return tx + (W + 300 - tx) * ease_in_back(u, 1.2)
    return W + 300.0

def pose(t):
    p = dict(dx=0, dy=0, ew=1.15, eh=1.25, blink=1.0, look=0.0, happy=0, mouth=1.0,
             brow=[-27.0, -27.0], btilt=[-3.0, -3.0])
    # brows: low and focused while flying, spring up high on landing
    if t < T_IN1:
        p["brow"] = [-10.0, -10.0]; p["btilt"] = [4.0, 4.0]; p["mouth"] = 0.75
    else:
        b = -27 - 12 * spring(t - T_IN1, 1, 2.2, 5.5)
        p["brow"] = [b, b]
        p["mouth"] = 1.2 + 0.15 * spring(t - T_IN1, 1, 2.2, 6)
    # quick alternating brow wiggle after landing and again later
    for t0, amp in ((0.72, 7), (T_WIG, 8)):
        u = t - t0
        if 0 <= u < 0.55:
            env = math.sin(math.pi * u / 0.55)
            w = amp * env * math.sin(2 * math.pi * 4.5 * u)
            p["brow"][0] -= w; p["brow"][1] += w
    if T_HAPPY0 <= t < T_HAPPY1:
        p["happy"] = 1; p["mouth"] = 1.3
        p["brow"] = [-22 - 4 * spring(t - T_HAPPY0, 1, 3, 6)] * 2
    # glance toward the bubble once it is up
    if t > T_HAPPY1:
        p["look"] = 4 * smooth((t - T_HAPPY1) / 0.25) * (1 - smooth((t - 3.6) / 0.3))
    # blink
    u = t - T_BLINK
    if 0 <= u < 0.16: p["blink"] = 1 - 0.92 * (1 - abs(u / 0.08 - 1))
    # little happy bounce while greeting
    if T_HAPPY0 <= t < 2.1: p["dy"] = -abs(math.sin((t - T_HAPPY0) * math.pi * 3.2)) * 5 * (1 - (t - T_HAPPY0) / 1.05)
    # anticipation before leaving
    if T_OUT0 - 0.15 <= t < T_OUT0: p["brow"] = [-34.0, -34.0]
    return p

def squash(t, vx):
    """returns sx, sy, hop (px up)"""
    sx = sy = 1.0; hop = 0.0
    sp = min(1.0, abs(vx) / 45.0)
    if sp > 0.02:
        sx = 1 + 0.32 * sp; sy = 1 - 0.16 * sp
    if T_IN1 - 0.06 <= t < T_IN1 + 0.9:
        s = spring(t - (T_IN1 - 0.06), 0.16, 2.4, 6.5)
        sx, sy = sx * (1 - s), sy * (1 + s)
        hop = 22 * max(0, math.sin(math.pi * (t - T_IN1) / 0.34)) if t - T_IN1 < 0.34 else 0
    if T_OUT0 - 0.15 <= t < T_OUT0:                     # wind up, squash back
        u = (t - (T_OUT0 - 0.15)) / 0.15
        sx *= 1 - 0.10 * math.sin(math.pi * u * 0.5); sy *= 1 + 0.08 * math.sin(math.pi * u * 0.5)
    return sx, sy, hop

LY = (0.18, 0.36, 0.52, 0.68, 0.84)
LL = (0.7, 1.0, 0.55, 0.9, 0.6)

def speed_lines(d, cx, cy, sx, sy, vx):
    if vx <= 0: return                       # only trail the main left to right travel
    trail = min(1.0, vx / 40.0)
    if trail < 0.05: return
    dirn = 1 if vx > 0 else -1
    pw, ph = PW * K * sx, PH * K * sy
    edge = cx - dirn * pw / 2
    top = cy - ph / 2
    for i in range(5):
        ln = (60 + 110 * LL[i]) * trail
        y = top + ph * LY[i]
        gap = 8 + 5 * (i % 3)
        x0 = edge - dirn * gap; x1 = x0 - dirn * ln
        col = mix(BG, DIM if i % 2 else ACCENT, 0.35 + 0.5 * trail)
        thick_line(d, x0 * SS, y * SS, x1 * SS, y * SS, 5 * SS, col)

# ------------------------------------------------------------------ bubble
BUB = (372, 96, 604, 256)        # x0, y0, x1, y1 in output px
TAIL_TIP = (340, 202)

def bubble(canvas, sc, sc_name, alpha=255):
    if sc <= 0.01: return
    x0, y0, x1, y1 = BUB
    lay = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(lay)
    S = SS
    d.rounded_rectangle([x0 * S, y0 * S, x1 * S, y1 * S], radius=30 * S, fill=PLATE, outline=TRACK, width=3 * S)
    tail = [(x0 * S + 2 * S, (TAIL_TIP[1] - 24) * S), (TAIL_TIP[0] * S, TAIL_TIP[1] * S), (x0 * S + 2 * S, (TAIL_TIP[1] + 20) * S)]
    d.polygon(tail, fill=PLATE)
    d.line([tail[0], tail[1], tail[2]], fill=TRACK, width=3 * S, joint="curve")
    cxm = (x0 + x1) / 2 * S
    d.text((cxm, (y0 + 48) * S), "HI!", font=F_HI, fill=FG, anchor="mm")
    # name line on its own layer so it can pop after the HI
    name = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    dn = ImageDraw.Draw(name)
    dn.text((cxm, (y0 + 106) * S), "I'm Grokky", font=F_NAME, fill=TEXT, anchor="mm")
    dn.text((cxm, (y0 + 136) * S), "McGrokface", font=F_NAME, fill=ACCENT, anchor="mm")
    if sc_name > 0.01:
        name = scale_about(name, sc_name, (cxm, (y0 + 120) * S))
        lay.alpha_composite(name)
    lay = scale_about(lay, sc, (TAIL_TIP[0] * S, TAIL_TIP[1] * S))
    canvas.alpha_composite(lay)

def scale_about(img, s, c):
    if abs(s - 1) < 1e-3: return img
    w, h = img.size
    a = 1 / s
    return img.transform((w, h), Image.AFFINE, (a, 0, c[0] - a * c[0], 0, a, c[1] - a * c[1]), resample=Image.BICUBIC)

# ------------------------------------------------------------------ render
def render():
    n = int(TOTAL * 1000 / FPS_MS)
    dt = FPS_MS / 1000
    frames = []
    for i in range(n):
        t = i * dt
        x = face_x(t); vx = (face_x(t + dt / 2) - face_x(t - dt / 2))
        if x < -250 or x > W + 290: vx = 0
        canvas = Image.new("RGBA", (W * SS, H * SS), BG + (255,))
        d = ImageDraw.Draw(canvas)
        sx, sy, hop = squash(t, vx)
        cy = HOME[1] - hop
        if -250 < x < W + 290:
            p = pose(t)
            layer, m = face_layer(p)
            if vx > 8:
                ghost, _ = face_layer(p, alpha=255)
                dirn = 1 if vx > 0 else -1
                for k, a in ((2, 0.16), (1, 0.30)):
                    g = ghost.copy(); g.putalpha(g.getchannel("A").point(lambda v: int(v * a)))
                    place(canvas, g, m, x - dirn * k * 0.55 * abs(vx), cy, sx, sy)
            speed_lines(d, x, cy, sx, sy, vx)
            place(canvas, layer, m, x, cy, sx, sy, blur=min(max(vx, 0) * 0.5, 26) * SS)
        # bubble springs in from its tail, name line follows, both shrink out before the exit
        sc = pop(t - T_BUB)
        scn = pop(t - T_NAME)
        if t >= T_BUB_OUT:
            u = (t - T_BUB_OUT) / 0.18
            out = 1 - ease_in_back(u, 1.8) if u < 1 else 0
            sc *= out; scn *= out
        bubble(canvas, sc, scn)
        frames.append(canvas.convert("RGB").resize((W, H), Image.LANCZOS))
    return frames

def save_gif(frames, path):
    # one shared palette from a spread of frames, no dithering, keeps edges clean and the file small
    picks = [frames[i] for i in range(0, len(frames), max(1, len(frames) // 12))]
    strip = Image.new("RGB", (W, H * len(picks)))
    for j, f in enumerate(picks): strip.paste(f, (0, H * j))
    pal = strip.quantize(colors=96, method=Image.MEDIANCUT)
    q = [f.quantize(palette=pal, dither=Image.Dither.NONE) for f in frames]
    q[0].save(path, save_all=True, append_images=q[1:], duration=FPS_MS, loop=0, optimize=True, disposal=1)

if __name__ == "__main__":
    fr = render()
    os.makedirs(os.path.dirname(os.path.abspath(OUT)), exist_ok=True)
    save_gif(fr, OUT)
    if FRAMES_DIR:
        os.makedirs(FRAMES_DIR, exist_ok=True)
        for i, f in enumerate(fr): f.save(os.path.join(FRAMES_DIR, "f%03d.png" % i))
    print("wrote", OUT, len(fr), "frames", os.path.getsize(OUT), "bytes")

#!/usr/bin/env python3
"""Build the desktop preview tool, run it, and write GIFs plus a contact sheet.

usage: python3 tools/sim/render_previews.py [out_dir] [--docs]
  --docs also copies the per-state and per-motion GIFs into docs/faces/ for the README gallery,
  and the status board GIFs into docs/status/ for the relay guide.
Needs g++, git and Pillow (pip install pillow).
"""
import os, shutil, struct, subprocess, sys, tempfile
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ARGS = [a for a in sys.argv[1:] if not a.startswith("--")]
DOCS = "--docs" in sys.argv
OUT = os.path.abspath(ARGS[0] if ARGS else os.path.join(HERE, "out"))
DOCS_DIR = os.path.join(HERE, "..", "..", "docs", "faces")
STATUS_DIR = os.path.join(HERE, "..", "..", "docs", "status")
os.makedirs(OUT, exist_ok=True)

# frame (seconds) used for each face on the contact sheet
SHEET_T = {"oooh": 1.5, "excited": 1.4, "error": 0.12, "done": 2.6, "celebrate": 1.2, "grin": 1.6, "stare": 2.8}
# filmstrips: frame times (seconds) for the animated sequences
STRIPS = {"oooh": [0, 0.2, 0.4, 0.6, 0.8, 1.1, 1.4, 1.7, 2.0, 2.3, 2.7, 3.2],
          "seq_excited_whoosh_slideout": [0.2, 0.28, 0.36, 0.44, 0.52, 0.6, 0.7, 0.85, 1.2, 2.25, 2.35, 2.45, 2.6, 2.8, 3.1],
          "error": [0, 0.1, 0.2, 0.3, 0.45, 0.6, 0.9]}
ORDER = ["idle", "thinking", "working", "waiting_on_you", "done", "error", "sleeping", "celebrate",
         "confused", "oooh", "smug", "stare", "grin", "nervous", "blank", "excited", "smirk"]

def load(path):
    with open(path, "rb") as f:
        w, h, n, ms = struct.unpack("<4i", f.read(16))
        frames = []
        for _ in range(n):
            buf = f.read(w * h * 2)
            px = struct.unpack("<%dH" % (w * h), buf)
            rgb = bytearray(w * h * 3)
            for i, v in enumerate(px):
                r = (v >> 11) & 31; g = (v >> 5) & 63; b = v & 31
                rgb[3 * i] = (r << 3) | (r >> 2); rgb[3 * i + 1] = (g << 2) | (g >> 4); rgb[3 * i + 2] = (b << 3) | (b >> 2)
            frames.append(Image.frombytes("RGB", (w, h), bytes(rgb)))
    return frames, ms

def main():
    subprocess.run([os.path.join(HERE, "build_sim.sh")], check=True)
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run([os.path.join(HERE, ".gfxsim"), tmp], check=True)
        stills = {}
        for fn in sorted(os.listdir(tmp)):
            name = fn[:-4]
            frames, ms = load(os.path.join(tmp, fn))
            step = 2 if len(frames) > 300 else 1                 # keep long GIFs small
            frames_g = frames[::step]
            frames_g[0].save(os.path.join(OUT, name + ".gif"), save_all=True, append_images=frames_g[1:],
                             duration=ms * step, loop=0, optimize=True)
            if name in STRIPS:
                times = STRIPS[name]
                strip = Image.new("RGB", (len(times) * 140, 120))
                for j, t in enumerate(times):
                    strip.paste(frames[min(len(frames) - 1, int(t * 1000 / ms))].resize((140, 120), Image.LANCZOS), (j * 140, 0))
                strip.save(os.path.join(OUT, "filmstrip_" + name + ".png"))
            if name in ORDER:
                t = SHEET_T.get(name, 2.0)
                stills[name] = frames[min(len(frames) - 1, int(t * 1000 / ms))]
                stills[name].save(os.path.join(OUT, name + ".png"))
            if DOCS and (name in ORDER or name.startswith("motion_")):
                os.makedirs(DOCS_DIR, exist_ok=True)
                shutil.copy(os.path.join(OUT, name + ".gif"), os.path.join(DOCS_DIR, name + ".gif"))
            if DOCS and name.startswith("status_"):
                os.makedirs(STATUS_DIR, exist_ok=True)
                shutil.copy(os.path.join(OUT, name + ".gif"), os.path.join(STATUS_DIR, name + ".gif"))
            print("wrote", name)
    # contact sheet
    cols, w, h, pad, lab = 4, 280, 240, 12, 26
    rows = (len(ORDER) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * (w + pad) + pad, rows * (h + lab + pad) + pad), (24, 25, 28))
    d = ImageDraw.Draw(sheet)
    try:
        font = ImageFont.truetype("DejaVuSans.ttf", 16)
    except OSError:
        font = ImageFont.load_default()
    for i, name in enumerate(ORDER):
        x = pad + (i % cols) * (w + pad); y = pad + (i // cols) * (h + lab + pad)
        sheet.paste(stills[name], (x, y + lab))
        d.text((x + 2, y + 4), name, fill=(220, 218, 210), font=font)
    sheet.save(os.path.join(OUT, "contact_sheet.png"))
    print("wrote contact_sheet.png to", OUT)

if __name__ == "__main__":
    main()

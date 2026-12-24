"""Renders recorded views with several sets of strengths. offline.py FOLDER VIEW[,VIEW] "SET" ["SET" ...]   A SET is "name=value ..." or "off"."""
import os
import subprocess
import sys
from pathlib import Path
from PIL import Image

root, folder = Path(__file__).resolve().parents[1], Path(sys.argv[1])
views, sets = sys.argv[2].split(","), sys.argv[3:]
off = "bounce=0 occlusion=0 shafts=0 contact=0 contrast=0 saturation=0 bloom=0 toning=0 clouds=0"
sheet = Image.new("RGB", (960 * len(sets), 540 * len(views)))
for y, view in enumerate(views):
    for x, s in enumerate(sets):
        out = folder/f"out_{view}_{x}.bmp"
        run = subprocess.run([root/"build/Release/bench.exe", folder/f"in{view}.txt", out, "48", *(off if s == "off" else s).split()], capture_output=True, text=True, env=dict(os.environ, RADIANCE_SHADERS=str(root/"src/shaders")))
        if run.returncode: raise SystemExit(run.stdout + run.stderr)
        if not x: print(run.stdout.splitlines()[-1])
        sheet.paste(Image.open(out).convert("RGB").resize((960, 540), Image.LANCZOS), (960 * x, 540 * y))
sheet.save(folder/"sheet.png")

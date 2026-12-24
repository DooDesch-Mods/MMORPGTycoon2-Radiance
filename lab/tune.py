"""Shows one view with several sets of strengths. tune.py OUT X Y Z DISTANCE "name=value ..." ["name=value ..."]   Needs a running lab with the live package.
An empty set shows the defaults, "off" the picture of the game. X = "-" keeps the camera."""
import sys
import time
from pathlib import Path
from PIL import Image
import lab

out, x, y, z, d, *sets = sys.argv[1:]
if x != "-": lab.ask("look", [float(v) for v in (x, y, z, d)]); time.sleep(1)
tiles = []
for i, s in enumerate(sets):
    (Path(lab.__file__).parent/"live.txt").write_text("" if s == "off" else s.replace("=", " ").replace(" ", "\n", 0), encoding="utf-8")
    lab.ask("set", {"enabled": s == "off"})  # only a changed value reaches the mod
    for a in lab.ask("set", {"enabled": s != "off"}):
        if not a["ok"]: raise SystemExit(a)
    time.sleep(.7); lab.ask("shot", f"{out}_{i}"); tiles.append(Image.open(lab.OUT/f"{out}_{i}.png"))
columns = 2 if len(tiles) > 1 else 1
sheet = Image.new("RGB", (960 * columns, 540 * ((len(tiles) + columns - 1) // columns)))
for i, t in enumerate(tiles): sheet.paste(t.resize((960, 540), Image.LANCZOS), (960 * (i % columns), 540 * (i // columns)))
sheet.save(lab.OUT/f"{out}.png"); print(lab.OUT/f"{out}.png")

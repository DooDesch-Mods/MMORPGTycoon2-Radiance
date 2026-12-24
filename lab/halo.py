"""Light around objects that do not glow: compares an older package (build/old) with the new one, same view and same steps.
A lab build that is newer than the sources also writes what the sun sees. halo.py TAG   Run it through _game-test/lab_slot.py."""
import subprocess
import sys
import time
from pathlib import Path
import numpy as np
from PIL import Image
import lab

tag = sys.argv[1]
TOWN, PART = [6950, 15, 6330, 260], (400, 540, 1000, 878)
library = lab.BUILD/"live/doodesch.radiance/MT2Radiance.dll"
sources = max(p.stat().st_mtime for folder in ("src", "lab") for p in (lab.BUILD.parent/folder).rglob("*") if p.suffix in (".h", ".cpp"))
packages = ["old", "package"] + (["live"] if library.is_file() and library.stat().st_mtime > sources else [])
serve = subprocess.Popen([sys.executable, "-u", Path(__file__).with_name("lab.py"), "serve", "300", "old"], stdout=subprocess.PIPE, text=True, encoding="utf-8", errors="replace")
for line in serve.stdout:
    print(line, end="", flush=True)
    if " READY " in line: break
else: raise SystemExit(serve.wait() or 1)

shots = []
def shot(name):
    lab.ask("shot", f"{tag}_{name}"); shots.append(name); print("shot", name, flush=True)
def write_sun_view():
    (lab.OUT/"sunview.txt").write_text(tag); time.sleep(3)
    if (lab.OUT/"sunview.txt").exists(): print("error: the sun's view was not written", flush=True); return
    for kind in ("paint", "glow"):
        data = np.fromfile(lab.OUT/f"{tag}_{kind}.raw", np.uint8)
        if not data.size: print(f"error: no {kind} in the sun's view", flush=True); continue
        size = int((data.size // 4) ** .5); data = data.reshape(size, size, 4); drawn = data[..., 3] > 127
        if drawn.any(): print(kind, f"drawn {drawn.mean():.4f}, mean {data[drawn][:, :3].mean(0).round(1)}, not black {(data[drawn][:, :3].max(1) > 0).mean():.3f}", flush=True)
        else: print(kind, "nothing drawn", flush=True)
        Image.fromarray(data[..., :3]).save(lab.OUT/f"{tag}_{kind}.png")
for package in packages:
    if package != "old": lab.ask("restart", package)
    # Objects still grow out of the ground right after loading.
    time.sleep(8); lab.ask("time.set", {"paused": True, "speed": 1.0}); lab.ask("look", TOWN); time.sleep(2); shot(f"{package}_start")
    for turn in (1, 2):
        lab.ask("set", {"enabled": False}); time.sleep(1); lab.ask("set", {"enabled": True}); time.sleep(3); shot(f"{package}_again{turn}")
    if package == "live": write_sun_view()
sheet = Image.new("RGB", (3 * 600, len(packages) * 338))
for i, name in enumerate(shots): sheet.paste(Image.open(lab.OUT/f"{tag}_{name}.png").convert("RGB").crop(PART), (i % 3 * 600, i // 3 * 338))
sheet.save(lab.OUT/f"{tag}.png"); print(lab.OUT/f"{tag}.png", *shots, flush=True)
lab.ask("quit", None)
print(serve.stdout.read(), end="", flush=True)
raise SystemExit(serve.wait())

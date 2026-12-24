"""Looks for a bright rim around buildings that do not glow. It shows only after some starts, so an older package (build/old) and the new one
(build/new) take turns until the older one shows it. The new one then takes the pairs and the title. halo.py TAG   Run it through _game-test/lab_slot.py."""
import subprocess
import sys
import time
from pathlib import Path
import numpy as np
from PIL import Image
import lab

tag = sys.argv[1]
ROUNDS, TOWN, PART = 5, [6950, 15, 6330, 260], (400, 540, 1000, 878)
here = Path(__file__).resolve().parent
serve = subprocess.Popen([sys.executable, "-u", here/"lab.py", "serve", "400", "old"], stdout=subprocess.PIPE, text=True, encoding="utf-8", errors="replace")
for line in serve.stdout:
    print(line, end="", flush=True)
    if " READY " in line: break
else: raise SystemExit(serve.wait() or 1)

def rim(name):
    """Brightness of the ground next to the house, 1 is the open ground: about 0.95 without the mod, at most 0.8 with it, more than 0.9 with the rim."""
    grey = np.asarray(Image.open(lab.OUT/f"{name}.png").convert("RGB")).astype(float) @ [.2126, .7152, .0722]
    return grey[660:760, 668:684].mean() / grey[700:800, 700:780].mean()
def works(answers):
    if isinstance(answers, dict) or not all(a["ok"] for a in answers): lab.ask("quit", None); raise SystemExit(f"error: the mod does not answer: {answers}")
found, shots, values = False, [], {"old": [], "new": []}
for turn in range(1, ROUNDS + 1):
    for package in ("old", "new"):
        if shots: lab.ask("restart", package)
        # Objects still grow out of the ground right after loading.
        time.sleep(8); lab.ask("time.set", {"paused": True, "speed": 1.0}); works(lab.ask("set", {"enabled": True})); lab.ask("look", TOWN); time.sleep(2)
        name = f"{tag}_{package}{turn}"; lab.ask("shot", name); shots.append(name); values[package].append(round(rim(name), 2)); print(name, values[package][-1], flush=True)
        found = found or package == "old" and values["old"][-1] > .9
    if found: break
print(f"RIM {'seen' if found else 'never seen'} with the older package, older {values['old']}, new {values['new']}", flush=True)
sheet = Image.new("RGB", (2 * 600, (len(shots) + 1) // 2 * 338))
for i, name in enumerate(shots): sheet.paste(Image.open(lab.OUT/f"{name}.png").convert("RGB").crop(PART), (i % 2 * 600, i // 2 * 338))
sheet.save(lab.OUT/f"{tag}_rim.png"); print(lab.OUT/f"{tag}_rim.png", flush=True)
pairs = subprocess.run([sys.executable, here/"pairs.py", tag, "town", "hill", "mushroom", "coast", "wide"]).returncode
lab.ask("title", None); time.sleep(8); lab.ask("shot", f"{tag}_title"); print(f"PAIRS {pairs}", flush=True)
lab.ask("quit", None)
print(serve.stdout.read(), end="", flush=True)
raise SystemExit(serve.wait() or pairs)

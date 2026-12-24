"""Shows what happens when the game uses its own shader for buildings instead of the changed one: a bright rim without a way out, none with one of the two.
cause.py TAG   Run it through _game-test/lab_slot.py."""
import json
import subprocess
import sys
import time
from pathlib import Path
import numpy as np
from PIL import Image
import lab

tag, TOWN, PART = sys.argv[1], [6950, 15, 6330, 260], (400, 540, 1000, 878)
LOG, FAULT = lab.PROFILE/"logs/framework.jsonl", lab.OUT/"fault.txt"
STARTS = ("raw", "repair", "mask", "none")
shots, read = [], 0

def lines():
    """Warnings and errors of the mod since the last call."""
    global read
    with open(LOG, encoding="utf-8", errors="replace") as file:
        file.seek(read); text = file.read(); read = file.tell()
    for line in text.splitlines():
        try: entry = json.loads(line)
        except ValueError: print("warn: log line cut:", line[:80], flush=True); continue
        if entry.get("mod") == "doodesch.radiance" and entry["level"] != "info": print("  ", entry["level"], entry["message"][:200], flush=True)
def set_fault(kind):
    if kind == "none": FAULT.unlink(missing_ok=True)
    else: FAULT.write_text(kind)
def rim(name):
    """Brightness of the ground next to a house, 1 is the open ground: about 0.8 with the mod, more than 0.9 with the rim."""
    lab.ask("shot", f"{tag}_{name}"); shots.append(name)
    grey = np.asarray(Image.open(lab.OUT/f"{tag}_{name}.png").convert("RGB")).astype(float) @ [.2126, .7152, .0722]
    return float(grey[660:760, 668:684].mean() / grey[700:800, 700:780].mean())

if LOG.is_file(): read = LOG.stat().st_size
set_fault(STARTS[0])
serve = subprocess.Popen([sys.executable, "-u", Path(__file__).with_name("lab.py"), "serve", "300", "live"], stdout=subprocess.PIPE, text=True, encoding="utf-8", errors="replace")
for line in serve.stdout:
    print(line, end="", flush=True)
    if " READY " in line: break
else: raise SystemExit(serve.wait() or 1)
for turn, kind in enumerate(STARTS):
    if turn: set_fault(kind); lab.ask("restart", "live")
    # Objects still grow out of the ground right after loading.
    time.sleep(8); lab.ask("time.set", {"paused": True, "speed": 1.0}); lab.ask("look", TOWN); time.sleep(2)
    print(f"{kind} {rim(kind):.2f}", flush=True); lines()
set_fault("none")
sheet = Image.new("RGB", (2 * 600, 2 * 338))
for i, name in enumerate(shots): sheet.paste(Image.open(lab.OUT/f"{tag}_{name}.png").convert("RGB").crop(PART), (i % 2 * 600, i // 2 * 338))
sheet.save(lab.OUT/f"{tag}.png"); print(lab.OUT/f"{tag}.png", *shots, flush=True)
lab.ask("quit", None)
print(serve.stdout.read(), end="", flush=True)
raise SystemExit(serve.wait())

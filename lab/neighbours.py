"""Starts the package alone and then together with other mods, measures the rim around a house and prints what the mods wrote to the log.
neighbours.py TAG FOLDER [FOLDER ...]   each FOLDER is an unpacked mod. Run it through _game-test/lab_slot.py."""
import json
import subprocess
import sys
import time
from pathlib import Path
import numpy as np
from PIL import Image
import lab

tag, others, TOWN = sys.argv[1], sys.argv[2:], [6950, 15, 6330, 260]
for folder in others:
    if not (Path(folder)/"mod.json").is_file(): raise SystemExit(f"error: no mod in {folder}")
LOG = lab.PROFILE/"logs/framework.jsonl"; read = LOG.stat().st_size if LOG.is_file() else 0
own = {"doodesch.radiance", *(Path(f).name for f in others)}
def lines():
    global read
    with open(LOG, encoding="utf-8", errors="replace") as file:
        file.seek(read); text = file.read(); read = file.tell()
    for line in text.splitlines():
        try: entry = json.loads(line)
        except ValueError: print("warn: log line cut:", line[:80], flush=True); continue
        if entry.get("mod") in own: print("  ", entry["mod"], entry["level"], entry["message"][:180], flush=True)
def rim(name):
    """Brightness of the ground next to a house, 1 is the open ground: about 0.8 with the mod, more than 0.9 with a bright rim."""
    lab.ask("shot", f"{tag}_{name}")
    grey = np.asarray(Image.open(lab.OUT/f"{tag}_{name}.png").convert("RGB")).astype(float) @ [.2126, .7152, .0722]
    return float(grey[660:760, 668:684].mean() / grey[700:800, 700:780].mean())

serve = subprocess.Popen([sys.executable, "-u", Path(__file__).with_name("lab.py"), "serve", "240", "package"], stdout=subprocess.PIPE, text=True, encoding="utf-8", errors="replace")
for line in serve.stdout:
    print(line, end="", flush=True)
    if " READY " in line: break
else: raise SystemExit(serve.wait() or 1)
for name in ("alone", "together"):
    if name == "together": lab.ask("restart", {"package": "package", "with": others})
    # Objects still grow out of the ground right after loading.
    time.sleep(8); lab.ask("time.set", {"paused": True, "speed": 1.0}); lab.ask("look", TOWN); time.sleep(2)
    print(f"{name} {rim(name):.2f}", flush=True); lines()
lab.ask("quit", None)
print(serve.stdout.read(), end="", flush=True)
raise SystemExit(serve.wait())

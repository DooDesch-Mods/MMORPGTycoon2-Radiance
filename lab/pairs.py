"""Takes each view without and with the mod. pairs.py TAG [NAME ...]   Needs a running lab."""
import json
import sys
import time
from PIL import Image
import lab

VIEWS = {"town": [6950, 15, 6330, 260], "npc": [7050, 15, 6450, 80], "hill": [6690, 20, 6045, 140], "close": [6890, 15, 6370, 95], "mushroom": [7600, 10, 6400, 380], "coast": [6760, 15, 6400, 260], "wide": [6900, 15, 6300, 900], "shore": [5500, 10, 4500, 500]}
tag, names = sys.argv[1], sys.argv[2:] or list(VIEWS)
lab.ask("time.set", {"paused": True, "speed": 1.0})
for name in names:
    lab.ask("look", VIEWS[name]); time.sleep(1.2)
    for on in (False, True):
        answers = lab.ask("set", {"enabled": on})
        if isinstance(answers, dict) or not all(a["ok"] for a in answers): raise SystemExit(f"error: {json.dumps(answers)}")
        time.sleep(1.0)
        lab.ask("shot", f"{tag}_{name}_{'on' if on else 'off'}")
sheet = Image.new("RGB", (1920, 540 * len(names)))
for i, name in enumerate(names):
    for k, side in enumerate(("off", "on")): sheet.paste(Image.open(lab.OUT/f"{tag}_{name}_{side}.png").resize((960, 540), Image.LANCZOS), (960 * k, 540 * i))
sheet.save(lab.OUT/f"{tag}.png"); print(lab.OUT/f"{tag}.png")

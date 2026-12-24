"""What the pairs do not show: dungeons, edge smoothing, the title and the Performance mod. checks.py TAG PACKAGE   Needs a running lab."""
import json
import sys
import time
from PIL import Image
import lab

tag, package = sys.argv[1:3]
TOWN, SHADOWS, SHORE = [6950, 15, 6330, 260], [7050, 15, 6450, 80], [7600, 10, 6400, 380]
shots, bad = [], []

def shot(name):
    answer = lab.ask("shot", f"{tag}_{name}")
    if "error" in answer: bad.append(f"{name}: {answer['error']}"); return
    shots.append(name)

def look(place, name):
    lab.ask("look", place); time.sleep(1.5); shot(name)

def log_lines(part):
    log = lab.PROFILE/"logs/framework.jsonl"
    entries = [json.loads(line) for line in log.read_text(encoding="utf-8", errors="replace").splitlines() if line.startswith("{")]
    found = [f"{e['level']}: {e['message']}" for e in entries if e.get("mod") == "doodesch.radiance" or e.get("level") in ("error", "warn")]
    print(f"LOG {part}"); print("\n".join("  " + f[:300] for f in dict.fromkeys(found)), flush=True)

dungeons = lab.ask("dungeons.list", None)
print("DUNGEONS", json.dumps(dungeons)[:600], flush=True)
log_lines("first start")

performance = lab.MT2/"MMORPGTycoon2-Performance/build/package/doodesch.performance"
for name, spec in {
    "smooth": {"package": package, "prefs": {"Antialias": 1}},
    "both": {"package": package, "with": [str(performance)]},
}.items():
    lab.ask("restart", spec); time.sleep(12)
    lab.ask("time.set", {"paused": True, "speed": 1.0})
    for place, view in ((TOWN, "town"), (SHADOWS, "shadows"), (SHORE, "shore")): look(place, f"{name}_{view}")
    if name == "both":
        lab.ask("set", {"enabled": False}); time.sleep(1); shot("both_without"); lab.ask("set", {"enabled": True})
    log_lines(name)

print("TITLE", json.dumps(lab.ask("title", None))[:200]); time.sleep(6); shot("title")

sheet = Image.new("RGB", (1920, 540 * ((len(shots) + 1) // 2)))
for i, name in enumerate(shots):
    sheet.paste(Image.open(lab.OUT/f"{tag}_{name}.png").resize((960, 540), Image.LANCZOS), (960 * (i % 2), 540 * (i // 2)))
sheet.save(lab.OUT/f"{tag}_checks.png"); print(lab.OUT/f"{tag}_checks.png", *shots)
print("\n".join("error: " + b for b in bad))
lab.ask("quit", None)
raise SystemExit(1 if bad else 0)

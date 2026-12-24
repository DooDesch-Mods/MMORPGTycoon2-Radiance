"""One run without a helping hand: start, take the pairs, then stay open for tune.py until 'quit' or the end of the time. pictures.py TAG PACKAGE [VIEW ...]   Run it through _game-test/lab_slot.py."""
import subprocess
import sys
import time
from pathlib import Path
import lab

tag, package, *views = sys.argv[1:]
if views: views += [v for v in ("mushroom", "coast") if v not in views]
here = Path(__file__).resolve().parent
# The live build reads the shader files, so the look can change without a build.
# Files newer than that build may need another plugin, then the package with its own copy runs.
if package == "package":
    built = lab.BUILD/"live/doodesch.radiance/MT2Radiance.dll"
    newest = max(f.stat().st_mtime for f in (here.parent/"src").rglob("*") if f.is_file())
    if built.is_file() and built.stat().st_mtime > newest: package = "live"
    else: print("warn: the live build is older than the source, taking the package", flush=True)
lab.OUT.mkdir(parents=True, exist_ok=True)
serve = subprocess.Popen([sys.executable, "-u", here/"lab.py", "serve", "300", package], stdout=subprocess.PIPE, text=True, encoding="utf-8", errors="replace")
ready = False
for line in serve.stdout:
    print(line, end="", flush=True)
    if " READY " in line: ready = True; break
if not ready: raise SystemExit(serve.wait() or 1)
time.sleep(12)  # the title of the world fades out
pairs = subprocess.run([sys.executable, here/"pairs.py", tag, *views]).returncode
print(f"PAIRS {pairs}", flush=True)
checks = subprocess.run([sys.executable, "-u", here/"checks.py", tag, package]).returncode
print(f"CHECKS {checks}", flush=True)
print(serve.stdout.read(), end="", flush=True)
raise SystemExit(serve.wait() or pairs or checks)

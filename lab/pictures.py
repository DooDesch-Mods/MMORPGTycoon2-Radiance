"""One run without a helping hand: start, take the pairs, quit. pictures.py TAG PACKAGE [VIEW ...]   Run it through _game-test/lab_slot.py."""
import subprocess
import sys
import time
from pathlib import Path
import lab

tag, package, *views = sys.argv[1:]
here = Path(__file__).resolve().parent
lab.OUT.mkdir(parents=True, exist_ok=True)
serve = subprocess.Popen([sys.executable, "-u", here/"lab.py", "serve", "240", package], stdout=subprocess.PIPE, text=True, encoding="utf-8", errors="replace")
ready = False
for line in serve.stdout:
    print(line, end="", flush=True)
    if " READY " in line: ready = True; break
if not ready: raise SystemExit(serve.wait() or 1)
time.sleep(2)
pairs = subprocess.run([sys.executable, here/"pairs.py", tag, *views]).returncode
lab.ask("quit", None)
print(serve.stdout.read(), end="", flush=True)
raise SystemExit(serve.wait() or pairs)

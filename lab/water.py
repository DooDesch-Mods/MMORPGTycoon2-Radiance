"""Does the water of the game itself move? Pictures without Radiance, first while the game runs, then paused. water.py"""
import time
import numpy as np
from PIL import Image
import lab

PART = (slice(250, 850), slice(1150, 1550))     # open water in this view

def picture(name):
    lab.ask("shot", name)
    return np.asarray(Image.open(lab.OUT/f"{name}.png").convert("RGB")).astype(int)

lab.ask("set", {"enabled": False})
lab.ask("look", [7600.0, 10.0, 6400.0, 380.0])
for paused in (False, True):
    lab.ask("time.set", {"paused": paused, "speed": 1.0})
    time.sleep(1.5)
    start = time.time()
    first = picture(f"water_{int(paused)}_0")
    for i in (1, 2, 3):
        now = picture(f"water_{int(paused)}_{i}")
        change = abs(now - first)[PART]
        print(f"paused {paused}, after {time.time() - start:.1f} s: mean {change.mean():.2f}, 99 of 100 below {np.percentile(change, 99):.0f}, max {change.max()}", flush=True)
lab.ask("set", {"enabled": True})

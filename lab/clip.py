"""Films one view of the running lab. clip.py NAME X Y Z DISTANCE [PICTURES] [MILLISECONDS]"""
import sys
import time
import numpy as np
import cv2
import lab

name, *place = sys.argv[1:6]
count, pause = int(sys.argv[6]) if len(sys.argv) > 6 else 120, int(sys.argv[7]) if len(sys.argv) > 7 else 50
lab.ask("time.set", {"paused": False, "speed": 1.0}); lab.ask("look", [float(v) for v in place]); time.sleep(1.5)
raw = lab.OUT/"record.raw"; raw.unlink(missing_ok=True)
(lab.OUT/"record.tmp").write_text(f"{count} {pause}"); (lab.OUT/"record.tmp").replace(lab.OUT/"record.txt")
size, start = (540, 960, 3), time.time()
while not raw.is_file() or raw.stat().st_size < count * np.prod(size):
    if time.time() - start > 60: raise SystemExit("error: the game recorded nothing within 60 s")
    time.sleep(.2)
pictures = np.fromfile(raw, np.uint8).reshape((-1, *size))[:, ::-1, :, ::-1]
video = cv2.VideoWriter(str(lab.OUT/f"{name}.mp4"), cv2.VideoWriter_fourcc(*"avc1"), 1000 / pause, (960, 540))
if not video.isOpened(): raise SystemExit("error: no video encoder")
for picture in pictures: video.write(np.ascontiguousarray(picture))
video.release()
change = np.abs(pictures[0].astype(int) - pictures[min(20, len(pictures) - 1)].astype(int)).mean()
cv2.imwrite(str(lab.OUT/f"{name}.png"), pictures[0]); print(lab.OUT/f"{name}.mp4", len(pictures), "pictures, mean change", round(float(change), 2))

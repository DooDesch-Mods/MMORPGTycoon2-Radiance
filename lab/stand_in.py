"""Adds stand-ins for textures a recording lacks: colors of the sun's view and the maps of the terrain. stand_in.py INPUT.txt
The sun's view and the picture give positions and colors, the gaps are filled from their neighbours."""
import sys
from pathlib import Path
import numpy as np

path = Path(sys.argv[1]); files, values, keep = {}, {}, []
for line in path.read_text(encoding="utf-8").splitlines():
    kind, key, rest = line.split(" ", 2)
    if key in ("sunPaint", "sunGlow", "landHeight", "landPaint", "landNormal", "landTint", "landAmbient", "landScale", "landOffset"): continue
    keep.append(line)
    if kind == "file": w, h, depth, name = rest.split(" ", 3); files[key] = (int(w), int(h), depth == "1", name)
    else: values[key] = np.array([float(v) for v in rest.split()])
def load(key):
    w, h, depth, name = files[key]
    return np.fromfile(name, np.float32).reshape(h, w) if depth else np.fromfile(name, np.float16).reshape(h, w, 4).astype(np.float32)
def save(key, data):
    out = path.with_name(f"{path.stem}_{key}.raw"); data.astype(np.float16).tofile(out)
    keep.append(f"file {key} {data.shape[1]} {data.shape[0]} 0 {out.as_posix()}")
matrix = lambda key: values[key].reshape(4, 4).T
size, scale, offset = 1024, 1 / 8192, 4.0
view, projection = matrix("view"), matrix("projection")
color, normal, depth, sun = load("color"), load("normal"), load("depth"), load("shadow")

inverse = np.linalg.inv(matrix("shadow0")); h, w = sun.shape
v, u = np.mgrid[0:h, 0:w]
world = np.stack([(u + .5) / w, (v + .5) / h, 1 - sun, np.ones_like(sun)], -1) @ inverse.T
near, far = values["near"][0], values["far"][0]
eye = world @ view.T; clip = eye @ projection.T
x, y = clip[..., 0] / clip[..., 3] * .5 + .5, clip[..., 1] / clip[..., 3] * .5 + .5
H, W = depth.shape; px, py = np.clip((x * W).astype(int), 0, W - 1), np.clip((y * H).astype(int), 0, H - 1)
seen = (x > 0) & (x < 1) & (y > 0) & (y < 1) & (eye[..., 2] > 0)
there = far * near / (far - depth[py, px] * (far - near))
seen &= np.abs(there - eye[..., 2]) < 3

# The lowest point of each cell of the height map is the ground.
drawn = sun < .99999; gx, gz = ((world[..., 0] + offset) * scale * size).astype(int), ((world[..., 2] + offset) * scale * size).astype(int)
ok = drawn & (gx >= 0) & (gx < size) & (gz >= 0) & (gz < size)
height = np.full((size, size), np.inf, np.float32); np.minimum.at(height, (gz[ok], gx[ok]), world[..., 1][ok])
known = np.isfinite(height); height[~known] = 0
def spread(data, known, rounds):
    data, known = data.copy(), known.copy()
    for _ in range(rounds):
        total, count = np.zeros_like(data), np.zeros(known.shape, np.float32)
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            k = np.roll(known, (dy, dx), (0, 1)); total += np.roll(data, (dy, dx), (0, 1)) * (k[..., None] if data.ndim == 3 else k); count += k
        new = ~known & (count > 0); data[new] = total[new] / (count[new][:, None] if data.ndim == 3 else count[new]); known |= new
    return data
height = spread(height, known, 24)
# Bumps smaller than about 60 units are buildings and trees, not ground.
def window(data, pick, reach):
    for axis in (0, 1): data = pick.reduce([np.roll(data, s, axis) for s in range(-reach, reach + 1)])
    return data
height = window(window(height, np.minimum, 4), np.maximum, 4)
smooth = height.copy()
for _ in range(3): smooth = np.minimum(smooth, sum(np.roll(smooth, s, (0, 1)) for s in ((0, 1), (0, -1), (1, 0), (-1, 0))) / 4 + 1.5)
above = world[..., 1] - smooth[np.clip(gz, 0, size - 1), np.clip(gx, 0, size - 1)]
objects = drawn & ok & (above > 3)

bright = color[py, px, :3]
ground = np.zeros((size, size, 3), np.float32); count = np.zeros((size, size), np.float32); pick = ok & seen & ~objects
np.add.at(ground, (gz[pick], gx[pick]), bright[pick]); np.add.at(count, (gz[pick], gx[pick]), 1)
known = count > 0; ground[known] /= count[known][:, None]
# Lit colors are brighter than the paint below them.
ground = spread(ground, known, 200) * .72; ground[ground.sum(-1) == 0] = (.35, .5, .25)
paint = np.zeros((h, w, 4), np.float32); colored = objects & seen
paint[..., :3] = np.where(colored[..., None], np.clip(bright * .8 + .04, 0, 1), (.42, .36, .34)); paint[..., 3] = objects
slope = np.stack([-np.gradient(smooth, axis=1) / 8, np.ones_like(smooth), -np.gradient(smooth, axis=0) / 8], -1); slope /= np.linalg.norm(slope, axis=-1, keepdims=True)
one = np.ones((size, size, 1), np.float32)
save("sunPaint", paint); save("sunGlow", np.zeros((h, w, 4))); save("landHeight", np.concatenate([smooth[..., None], one * 0, one * 0, one], -1)); save("landPaint", np.concatenate([ground, one], -1))
save("landNormal", np.concatenate([slope * .5 + .5, one], -1)); save("landTint", np.zeros((4, 4, 4))); save("landAmbient", np.broadcast_to(np.float32([1, 1, 2, 1]), (4, 4, 4)))
keep += [f"value landScale {scale}", f"value landOffset {offset}"]
# Water carries a longer normal since the mod marks it.
n = normal[..., :3] * 2 - 1; length = np.linalg.norm(n, axis=-1); water = (length > .95) & (length < 1.1)
marked = normal.copy(); marked[water, :3] = n[water] * 4.0 * .5 + .5
keep = [k for k in keep if not k.startswith("file normal ")]; save("normal", marked)
path.write_text("\n".join(keep) + "\n", encoding="utf-8")
print(path.name, f"objects {objects.mean():.3f} of the sun's view, water {water.mean():.3f} of the picture, ground {smooth[known].min():.0f} to {smooth[known].max():.0f}")

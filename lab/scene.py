"""Writes a small ray traced scene in the format of the recorded game buffers. scene.py OUTDIR"""
import sys
from pathlib import Path
import numpy as np

W, H, ASPECT, NEAR, FAR = 1920, 1080, 1920 / 1080, 1.0, 4000.0
SHADOW, RANGE, EXTENT = 1024, 400.0, 60.0
out = Path(sys.argv[1]); out.mkdir(parents=True, exist_ok=True)

def unit(v): return v / np.linalg.norm(v, axis=-1, keepdims=True)

# low corner, high corner, paint
BOXES = [((-200, -1, -200), (200, 0, 200), (.32, .45, .16)), ((-14, 0, 8), (16, 14, 11), (.85, .82, .75)), ((-14, 0, -8), (-11, 14, 8), (.8, .1, .06)),
         ((1, 0, 0), (5, 4, 4), (.1, .25, .8)), ((8, 0, -3), (10, 9, -1), (.8, .5, .1)), ((-6, 0, -2), (-3, 2, 1), (.85, .85, .85)), ((-6, 6, 2), (6, 6.6, 8), (.7, .6, .5))]

def trace(origin, direction):
    best = np.full(direction.shape[:-1], np.inf); normal = np.zeros(direction.shape); paint = np.zeros(direction.shape)
    with np.errstate(divide="ignore", invalid="ignore"):
        for low, high, color in BOXES:
            a, b = (np.array(low) - origin) / direction, (np.array(high) - origin) / direction
            enter, leave = np.minimum(a, b), np.maximum(a, b)
            t = enter.max(-1); hit = (t < leave.min(-1)) & (t > 1e-3) & (t < best)
            axis = enter.argmax(-1); n = np.zeros(direction.shape); np.put_along_axis(n, axis[..., None], -np.sign(np.take_along_axis(direction, axis[..., None], -1)), -1)
            best = np.where(hit, t, best); normal[hit] = n[hit]; paint[hit] = color
    return best, normal, paint

eye, target = np.array([18.0, 13.0, -26.0]), np.array([-1.0, 3.0, 2.0])
f = unit(target - eye); r = unit(np.cross([0, 1, 0], f)); u = np.cross(f, r)
rotation = np.stack([r, u, f]); view = np.eye(4); view[:3, :3] = rotation; view[:3, 3] = -rotation @ eye
x, y = np.meshgrid(((np.arange(W) + .5) / W * 2 - 1) * ASPECT / 2, ((np.arange(H) + .5) / H * 2 - 1) / 2)
ray = np.stack([x, y, np.ones_like(x)], -1) @ rotation
z, n, paint = trace(eye, ray); sky = ~np.isfinite(z)

sun = unit(np.array([.75, .62, -.35])); lf = -sun; lr = unit(np.cross([0, 1, 0], lf)); lu = np.cross(lf, lr); lo = sun * RANGE / 2
light = np.eye(4); light[0, :3], light[1, :3], light[2, :3] = lr / EXTENT / 2, lu / EXTENT / 2, lf / RANGE
light[:3, 3] = [.5 - lr @ lo / EXTENT / 2, .5 - lu @ lo / EXTENT / 2, -lf @ lo / RANGE]
sx, sy = np.meshgrid(((np.arange(SHADOW) + .5) / SHADOW * 2 - 1) * EXTENT, ((np.arange(SHADOW) + .5) / SHADOW * 2 - 1) * EXTENT)
start = lo + sx[..., None] * lr + sy[..., None] * lu
sz, _, _ = trace(start, np.broadcast_to(lf, start.shape)); shadow = np.clip(sz / RANGE, 0, 1)

p = eye + ray * np.where(sky, 0, z)[..., None]
lit = np.isinf(trace(p + n * .02, np.broadcast_to(sun, p.shape))[0]) & ~sky
sunc, amb = np.array([1.0, .93, .8]), np.array([.30, .34, .42])
color = paint * (amb + 1.1 * sunc * (np.clip(n @ sun, 0, 1) * lit)[..., None]); color[sky] = (.35, .55, .85); color = np.clip(color, 0, 1)
color = np.where(color <= .0031308, color * 12.92, 1.055 * color ** (1 / 2.4) - .055)
stored = (n @ rotation.T) * .3 * .5 + .5; stored[sky] = 0
def rgba(name, rgb): np.concatenate([rgb, np.ones(rgb.shape[:2] + (1,))], -1).astype("<f2").tofile(out / name)
rgba("color.raw", color); rgba("normal.raw", stored); rgba("glow.raw", np.zeros_like(color))
depth = np.where(sky, 1, (FAR - FAR * NEAR / np.where(sky, 1, z)) / (FAR - NEAR)); depth.astype("<f4").tofile(out / "depth.raw"); shadow.astype("<f4").tofile(out / "shadow.raw")
projection = np.array([[2 / ASPECT, 0, 0, 0], [0, 2, 0, 0], [0, 0, 1, -NEAR], [0, 0, 1, 0]])
row = lambda k, v: f"value {k} " + " ".join(f"{float(e):.9g}" for e in np.ravel(v)) + "\n"
text = "".join(f"file {k} {w} {h} {d} {(out / (k + '.raw')).as_posix()}\n" for k, w, h, d in (("color", W, H, 0), ("glow", W, H, 0), ("normal", W, H, 0), ("depth", W, H, 1), ("shadow", SHADOW, SHADOW, 1)))
text += row("view", view.T) + row("projection", projection.T) + row("near", NEAR) + row("far", FAR) + row("shadow0", light.T) + row("cascades", 1) + row("cascadeNear", [0] * 4) + row("cascadeFar", [FAR] * 4)
text += row("sun", sun) + row("sunColor", sunc * 7) + row("shadowRange", RANGE) + row("fog", .0005) + row("groundFog", 0) + row("groundFogHeight", 0)
(out / "input.txt").write_text(text)

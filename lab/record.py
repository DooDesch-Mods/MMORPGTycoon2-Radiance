"""Turns a recorded trace into an input file for bench. record.py TRACE_NUMBER [SHOT] OUT.txt"""
import re
import sys
from pathlib import Path

folder = Path(__file__).resolve().parents[2]/"_game-test/radiance/out"
number, *rest = sys.argv[1:]
shot, out = (rest[0], rest[1]) if len(rest) > 1 else (number, rest[0])
programs, current = {}, None
for line in (folder/f"trace{number}.txt").read_text(encoding="utf-8", errors="replace").splitlines():
    if m := re.match(r"  first use of program (\d+)", line): current = programs.setdefault(int(m[1]), {})
    elif m := re.match(r"    u (\S+) @\d+ = (.*)", line): current[m[1]] = m[2]
occlusion = next(p for p in programs.values() if "cameraMatrix" in p and "zNear" in p)
world = next(p for p in programs.values() if "worldToLight[0]" in p and "directionalLightTexture" in p)
texture = lambda text: int(re.search(r"tex (\d+)\(", text)[1])
files = {}
for f in folder.glob(f"s{shot}_tex*.raw"):
    m = re.match(r"s\d+_tex(\d+)_(\d+)x(\d+)_(\w+)\.raw", f.name); files[int(m[1])] = (m[2], m[3], int(m[4] == "depth"), f.as_posix())
lines = []
def file(key, id): lines.append(f"file {key} " + " ".join(map(str, files[id])))
def value(key, text): lines.append(f"value {key} {text}")
# The scene framebuffer holds color, glow, normals and depth as textures 1 to 4.
file("color", 1); file("glow", 2); file("normal", texture(occlusion["textures[2]"])); file("depth", texture(occlusion["textures[0]"])); file("shadow", texture(world["shadowTexture"]))
if (sun := texture(world["directionalLightTexture"])) in files: file("sunMap", sun); value("worldScale", world["invWorldDims"])
value("view", world["worldToView"]); value("projection", world["viewToProjection"]); value("near", occlusion["zNear"]); value("far", occlusion["zFar"])
for i in range(4): value(f"shadow{i}", world[f"worldToLight[{i}]"])
value("cascades", 4 if world["cascades"] == "1" else 1); value("cascadeNear", world["cascadeNear"]); value("cascadeFar", world["cascadeFar"])
value("sun", world["lightSource[0].position"]); value("sunColor", "7 7 7"); value("shadowRange", world["shadowDepthRange"])
value("fog", occlusion["fogDensity"]); value("groundFog", occlusion["groundFogDensity"]); value("groundFogHeight", occlusion["groundFogHeight"])
Path(out).write_text("\n".join(lines) + "\n", encoding="utf-8"); print(out, world["cascades"], occlusion["fogDensity"], sorted(files))

"""Puts the lit shaders of the game together the way the game does. expand.py SHADERS [SHADERS...] OUTDIR"""
import re
import sys
from pathlib import Path

*sources, out = map(Path, sys.argv[1:]); out.mkdir(parents=True, exist_ok=True)

def text(name):
    for folder in sources:
        if (folder/name).is_file(): return (folder/name).read_text(encoding="utf-8", errors="replace")
    print(f"warn: {name} is missing"); return ""

def expand(name):
    return re.sub(r'^[ \t]*#include[ \t]+"([^"]+)".*$', lambda m: expand(m[1]), text(name), flags=re.M)

for file in sorted(sources[0].glob("*_f.glsl")):
    full = expand(file.name)
    if "#ifdef DEPTHONLY" in full and file.stem != "terrain_f":
        head, body = full.split("\n", 1) if full.lstrip().startswith("#version") else ("#version 330", full)
        for label, defines in (("sun", "LIT DEPTHONLY"), ("sunrez", "LIT DEPTHONLY REZ TEXTURE")):
            (out/f"{file.stem}_{label}.frag").write_text(head + "\n" + "".join(f"#define {d}\n" for d in defines.split()) + body, encoding="utf-8", newline="\n")
    if "shade_detailed(vec3 color" not in full or "calculate_shadow_illumination( vec4" not in full: continue
    head, body = full.split("\n", 1) if full.lstrip().startswith("#version") else ("#version 330", full)
    for label, defines in (("lit", "LIT TEXTURE"), ("instanced", "LIT TEXTURE INSTANCED COLOR_ARRAY")):
        (out/f"{file.stem}_{label}.frag").write_text(head + "\n" + "".join(f"#define {d}\n" for d in defines.split()) + body, encoding="utf-8", newline="\n")

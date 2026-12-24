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
    if "DEPTHONLY" not in full and "calculate_shadow_illumination( vec4" not in full: continue
    head, body = full.split("\n", 1) if full.lstrip().startswith("#version") else ("#version 330", full)
    own = [v for v in re.findall(r"^// variant (\w+)", text(file.name), flags=re.M) if v != "NONWORLD"]
    for mask in range(1 << len(own)):
        chosen = [v for i, v in enumerate(own) if mask >> i & 1]
        for extra in ("", "TEXTURE", "LIT", "LIT TEXTURE", "LIT TEXTURE INSTANCED COLOR_ARRAY"):
            defines = [*chosen, *extra.split()]
            (out/f"{file.stem}_{'_'.join(d.lower() for d in defines) or 'plain'}.frag").write_text(head + "\n" + "".join(f"#define {d}\n" for d in defines) + body, encoding="utf-8", newline="\n")

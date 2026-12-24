"""Short form of a trace: one line for each framebuffer change with its programs. digest.py TRACE"""
import re
import sys

uniforms, current, lines, draws, target = {}, None, [], [], None
def flush():
    if draws: lines.append(f"{target}: " + ", ".join(f"p{p} x{n} e{e}" for p, n, e in draws)); draws.clear()
for line in open(sys.argv[1], encoding="utf-8", errors="replace"):
    if m := re.match(r"  first use of program (\d+) (.*)", line): current = int(m[1]); uniforms[current] = [m[2]]
    elif line.startswith("    u "): uniforms[current].append(line[6:].strip())
    elif m := re.match(r"  draw x(\d+) elements (\d+) program (\d+)", line):
        if draws and draws[-1][0] == int(m[3]): draws[-1] = (draws[-1][0], draws[-1][1] + int(m[1]), draws[-1][2] + int(m[2]))
        else: draws.append((int(m[3]), int(m[1]), int(m[2])))
    elif m := re.match(r"bind (\w+) fbo (\d+)", line): flush(); target = f"{m[1]} fbo{m[2]}"
    elif re.match(r"clear|blit|  DUMP|END", line): flush(); lines.append("   " + line.strip())
print("\n".join(line[:400] for line in lines))
print()
for p, u in uniforms.items(): print(f"p{p} [{u[0]}] " + " ".join(x.split(" @")[0] for x in u[1:])[:330])

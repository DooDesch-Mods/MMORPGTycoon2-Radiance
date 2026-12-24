"""Lab for the Radiance mod: runs an own game copy with a copy of a populated world.

lab.py serve [seconds] [package]   start, load the world, then answer commands; run it through _game-test/lab_slot.py; RADIANCE_WORLD names the world to copy
lab.py ask OP [JSON]               send one command to the running lab and print the answer
Own commands: shot NAME, look X Y Z DISTANCE, trace, set {KEY: VALUE}, restart PACKAGE, quit. PACKAGE is a name or {"package": NAME, "with": [MOD FOLDER], "prefs": {KEY: VALUE}}. Everything else goes to the Framework."""
import ctypes, json, os, shutil, subprocess, sys, time, winreg
from ctypes import wintypes
from datetime import datetime
from pathlib import Path

MT2 = Path(__file__).resolve().parents[2]
SOURCE, LAB, GAME = MT2/"_game-backup/MT2-build-26719430/game", MT2/"_game-test", MT2/"_game-test/radiance/game"
FRAMEWORK, BUILD = MT2/"_wt/fw-modding/build/bin/Release", MT2/"MMORPGTycoon2-Radiance/build"
USER = next(p for p in (Path(os.environ["APPDATA"])/"VectorStorm/MMORPG Tycoon 2").iterdir() if p.name.isdigit())
OUT, PROFILE, WORLD = LAB/"radiance/out", GAME/"mt2fw-profile", os.environ.get("RADIANCE_WORLD", "MP Test")
kernel = ctypes.WinDLL("kernel32", use_last_error=True)

def say(text): print(f"{datetime.now():%H:%M:%S} {text}", flush=True)
def read(path):
    try: return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError): return None

def message_box(pid):
    """Text of the message box in which a failed assertion of the game waits for a click."""
    user, found = ctypes.windll.user32, []
    kind = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def inner(handle, _):
        size = user.SendMessageW(wintypes.HWND(handle), 0x000E, 0, 0); text = ctypes.create_unicode_buffer(size + 1)
        user.SendMessageW(wintypes.HWND(handle), 0x000D, size + 1, text); found.append(" ".join(text.value.split())); return True
    def outer(handle, _):
        owner, name = wintypes.DWORD(), ctypes.create_unicode_buffer(32)
        user.GetWindowThreadProcessId(wintypes.HWND(handle), ctypes.byref(owner)); user.GetClassNameW(wintypes.HWND(handle), name, 32)
        if owner.value == pid and name.value == "#32770": user.EnumChildWindows(wintypes.HWND(handle), visit, 0)
        return True
    visit = kind(inner); user.EnumWindows(kind(outer), 0)
    return max(found, key=len, default="")

def swap(new, final):
    # Windows refuses the exchange while the other side reads the file.
    for _ in range(200):
        try: os.replace(new, final); return
        except PermissionError: time.sleep(.02)
    raise RuntimeError(f"{final.name} stays locked")

def setup(package):
    spec = package if isinstance(package, dict) else {"package": package}; package = spec["package"]
    if not (GAME/"MT2.exe").is_file(): shutil.copytree(SOURCE, GAME, dirs_exist_ok=True)
    (GAME/"steam_appid.txt").write_text("486860")
    for n in ("WSOCK32.dll", "MT2Framework.dll"): shutil.copy2(FRAMEWORK/n, GAME/n)
    (GAME/"mt2fw.json").write_text(json.dumps({"enabled": True, "profile": str(PROFILE)}), encoding="utf-8")
    target = PROFILE/"mods/doodesch.radiance"
    if target.exists(): shutil.rmtree(target)
    if package != "none": shutil.copytree(BUILD/package/"doodesch.radiance", target)
    for other in (PROFILE/"mods").iterdir():
        if other.name != "doodesch.radiance": shutil.rmtree(other)
    for other in map(Path, spec.get("with", [])): shutil.copytree(other, PROFILE/"mods"/other.name)
    data = PROFILE/"game-data"/USER.name; save = data/"save"/WORLD
    if not (save/"autosave.vrz").is_file():
        save.mkdir(parents=True, exist_ok=True)
        for n in ("autosave.vrz", "autosave.meta.vrz", "recent.vrt"): shutil.copy2(USER/"save"/WORLD/n, save/n)
        for n in ("metagame.vrt", "vectorstorm.prefs", "binds.txt", "desktop.vrt"): shutil.copy2(USER/n, data/n)
    prefs = data/"vectorstorm.prefs"; wanted = {"Antialias": 0, "Bloom": 1, **spec.get("prefs", {})}
    kept = [l for l in prefs.read_text(encoding="utf-8").splitlines() if l.split(" ")[0] not in wanted]
    prefs.write_text("\n".join(kept + [f"{k} {v}" for k, v in wanted.items()]) + "\n", encoding="utf-8")

class Game:
    def __init__(self):
        env = dict(os.environ, SteamAppId="486860", SteamGameId="486860", RADIANCE_LAB=str(OUT), RADIANCE_SHADERS=os.environ.get("RADIANCE_SHADERS") or str(BUILD.parent/"src/shaders"))
        self.proc = subprocess.Popen([str(GAME/"MT2.exe")], cwd=GAME, env=env, creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS)
        kernel.SetProcessAffinityMask(wintypes.HANDLE(int(self.proc._handle)), ctypes.c_size_t(15)) or say("warn: affinity not set")
        self.diag = PROFILE/"diagnostics"; self.diag.mkdir(parents=True, exist_ok=True); say(f"pid {self.proc.pid}")
        self.status = self.wait("status", 120, lambda: (s := read(PROFILE/"status.json")) and s.get("pid") == self.proc.pid and s)
    def wait(self, what, seconds, probe):
        end = time.time() + seconds
        while time.time() < end:
            if value := probe(): return value
            if self.proc.poll() is not None: raise RuntimeError(f"game exited {self.proc.returncode:#x} while waiting for {what}")
            if text := message_box(self.proc.pid): raise SystemExit(f"error: the game stopped with a message: {text}")
            time.sleep(.03)
        raise RuntimeError(f"no {what} within {seconds} s")
    def ask(self, op, args=None, timeout=60):
        rid = os.urandom(8).hex()
        (self.diag/"request.tmp").write_text(json.dumps({"id": rid, "pid": self.proc.pid, "process_start_time": self.status["process_start_time"], "operation": op, "arguments": args or {}}), encoding="utf-8")
        for _ in range(100):
            try: os.replace(self.diag/"request.tmp", self.diag/"request.json"); break
            except PermissionError: time.sleep(.03)
        return self.wait("answer to " + op, timeout, lambda: (r := read(self.diag/"response.json")) and r.get("id") == rid and r)
    def step(self, label, op, args, passed, seconds=0):
        end = time.time() + seconds
        while not passed(answer := self.ask(op, args, 240)):
            if time.time() >= end: raise RuntimeError(f"{label}: {json.dumps(answer)[:500]}")
            time.sleep(1)
        say(f"ok {label}"); return answer
    def shot(self, name):
        rid = self.ask("capture")["id"]
        c = self.wait("capture", 30, lambda: (c := read(self.diag/"capture.json")) and c.get("id") == rid and c)
        src = Path(c["path"]); src = src if src.is_absolute() else PROFILE/src
        from PIL import Image
        Image.open(src).convert("RGB").save(OUT/f"{name}.png"); src.unlink()
        return {"file": str(OUT/f"{name}.png"), "size": [c["width"], c["height"]]}
    def look(self, x, y, z, distance):
        r = self.ask("camera.focus", {"x": x, "y": y, "z": z, "distance": distance})
        end = time.time() + 6
        while r["ok"] and time.time() < end:
            c = self.ask("camera.get")["result"]
            if abs(c["focus_x"] - x) + abs(c["focus_z"] - z) < .5 and abs(c["distance"] - distance) < .5: break
        return r

def command(game, c):
    op, args = c["op"], c.get("args")
    if op == "shot": return game.shot(args)
    if op == "look": return game.look(*args)
    if op == "trace":
        event = kernel.CreateEventA(None, False, False, b"Local\\radiance_trace"); kernel.SetEvent(event); time.sleep(3); return "traced"
    if op == "set": return [game.ask("plugin_request", {"id": "doodesch.radiance", "operation": "config.set", "arguments": {"key": k, "value": v}}) for k, v in args.items()]
    return game.ask(op, args)

def steam_runs():
    # Steam writes its user here after the login, and 0 while it is closed.
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam\ActiveProcess") as key: return winreg.QueryValueEx(key, "ActiveUser")[0] != 0

def start(package):
    for turn in range(120):
        if steam_runs(): break
        if turn == 0: say("warn: Steam does not run, the game would end at once; waiting for Steam")
        time.sleep(1)
    else: raise SystemExit("error: Steam does not run")
    setup(package); game = Game(); ok = lambda r: r["ok"]
    try:
        if (game.ask("engine_status").get("result") or {}).get("crash_report_active"): game.ask("dismiss_crash_report"); time.sleep(3)
        game.step("load", "load", {"path": f"save/{WORLD}/autosave.vrz"}, ok, 90)
        game.step("loaded", "world.status", {}, lambda r: r["ok"] and r["result"]["loaded"], 420)
    except RuntimeError: kill(game); raise
    say(f"READY {package}"); return game

def kill(game):
    if game and game.proc.poll() is None: game.proc.kill(); game.proc.wait(); say("warn: killed the own game process")
    log = PROFILE/"logs/framework.jsonl"
    if log.is_file(): shutil.copy2(log, OUT/"framework.jsonl")

def leave(game):
    game.ask("title"); game.step("exit", "exit", {}, lambda r: r["ok"], 120); game.proc.wait(60); say(f"exit code {game.proc.returncode}"); kill(game)

def serve(seconds, package):
    OUT.mkdir(parents=True, exist_ok=True)
    for n in ("cmd.json", "answer.json"): (OUT/n).unlink(missing_ok=True)
    if "LAB_SLOT" not in os.environ: sys.exit("error: start this through _game-test/lab_slot.py")
    game = None
    try:
        game = start(package); end = time.time() + seconds
        while time.time() < end:
            c = read(OUT/"cmd.json")
            if not c:
                if game.proc.poll() is not None: raise RuntimeError(f"game exited {game.proc.returncode:#x}")
                time.sleep(.03); continue
            try: (OUT/"cmd.json").unlink()
            except PermissionError: time.sleep(.02); continue
            if c["op"] == "quit": answer = "bye"
            elif c["op"] == "restart":
                old, game = game, None; leave(old); game = start(c["args"]); end = time.time() + seconds; answer = "ready"
            else:
                try: answer = command(game, c)
                except RuntimeError as error: answer = {"error": str(error)}
            (OUT/"answer.tmp").write_text(json.dumps({"id": c["id"], "answer": answer}), encoding="utf-8"); swap(OUT/"answer.tmp", OUT/"answer.json")
            if c["op"] == "quit": break
        leave(game); game = None
    finally:
        kill(game)

def ask(op, args):
    rid = os.urandom(8).hex()
    (OUT/"cmd.tmp").write_text(json.dumps({"id": rid, "op": op, "args": args}), encoding="utf-8"); swap(OUT/"cmd.tmp", OUT/"cmd.json")
    end = time.time() + (600 if op == "restart" else 90)
    while time.time() < end:
        a = read(OUT/"answer.json")
        if a and a["id"] == rid: return a["answer"]
        time.sleep(.03)
    raise SystemExit("error: no answer from the lab")

if __name__ == "__main__":
    a = sys.argv[1:]
    if a[0] == "serve": serve(float(a[1]) if len(a) > 1 else 300, a[2] if len(a) > 2 else "package")
    else: print(json.dumps(ask(a[1], json.loads(a[2]) if len(a) > 2 else None), indent=1))

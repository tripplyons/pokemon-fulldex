#!/usr/bin/env python3
"""sg_play.py -- drive the native Sacred Gold for Linux (built by build_sacred_gold_linux.sh) through the play-through
checklist inside Docker, with no display: Xvfb and Mesa in the container, input as X key presses and mouse clicks
(xdotool), screenshots of the game's window (ImageMagick's import), plus libsim's own test hooks for the frame-exact
part (FULLDEX_KEYS, FULLDEX_SHOT) and its quit file (fdquit.txt).

    sg_play.py --game DIR --save SAV --out DIR [--rom ROM] [--image IMG] [--docker-host URL] [--vpad BIN] [--steps a,b,...]

  --game   the program's folder (WORK/out/fulldex-native-heartgold); it is copied for each session, never changed
  --save   the save to start from; it is copied into OUT/save/sg.sav and the game writes only that copy. The route
           below starts from a save that stands at the door of Route 32's Pokemon Center (the user's own save).
  --out    evidence: OUT/<step>-*.png, OUT/<session>/log.txt, perf.log, fdhg.log, OUT/results.txt
  --image  the run image (default fdx-sgl-box64: tools/linux/native/Dockerfile, target run-box64; the x86_64 game
           runs under box64 with the arm64 host's SDL2 and Mesa). For the amd64 run stage give --image fdx-sgl-run
           --box ''.
  --docker-host  the Docker socket (default: $DOCKER_HOST)

Steps (default all; the order below each prints "PASS step: ..." or "FAIL step: ..." and goes to results.txt):
  boot        title screen, then Continue, then the overworld (keys from FULLDEX_KEYS)
  walk        walk from the Pokemon Center to Union Cave (FULLDEX_KEYS, frame-exact) and inside it
  battle      walk in the cave until a wild Pokemon appears; fight with the touch screen until the battle ends
  keys        a second session with no FULLDEX_KEYS (libsim ignores the keyboard's pad keys while it is set): title
              and Continue with A on the keyboard, then Down twice moves the player
  menus       party, bag, Pokedex: each opened by a tap on the touch menu, shot, closed with B on the keyboard
  save        Save by a tap, YES and the confirm with A; the save file must change
  reload      a third session from the saved file: Continue lands where the keyboard session saved
  pad         a game controller: vpad.c's uinput Xbox 360 pad (--vpad, else built with --build-image's zig; the
              container runs --privileged for
              /dev/uinput): A through the title, D-pad Down walks, B closes the party screen
  ffwd        game frames per second of wall time, then with the fast forward key (Space) held
  wide        Wide=1: the wide overworld (16:9 top screen) and a wide battle
  audio       SDL's disk audio driver: the game's sound as samples, counted non-silent
"""
import argparse, os, shutil, struct, subprocess, sys, time, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
ROM_DEFAULT = os.path.expanduser("~/Documents/roms/Pokemon SacredGold.nds")
PROG = "fulldex-native-heartgold"

# The frame-exact route from the Pokemon Center's door to inside Union Cave (A through the title and Continue first).
TO_CAVE = ("400-403:A,500-503:A,600-603:A,700-703:A,800-803:A,900-903:A,1000-1003:A,1150-1300:DOWN,1310-1400:LEFT,"
           "1420-1468:DOWN,1480-1530:DOWN,1540-1590:LEFT,1600-1650:UP,1660-1676:LEFT,1690-1730:UP,1740-1748:LEFT,"
           "1760-1800:UP,2150-2190:LEFT")   # (the last: out of the entrance's light, after which the keyboard moves the player)
# pacing in the cave between the entrance's tile and the one left of it, where wild Pokemon appear
PACE = ",".join("%d-%d:RIGHT,%d-%d:LEFT" % (f, f + 40, f + 45, f + 85) for f in range(2250, 4150, 95))
BOOT = "400-403:A,500-503:A,600-603:A,700-703:A,800-803:A,900-903:A,1000-1003:A"
KEY = {"A": "z", "B": "x", "X": "c", "Y": "v", "L": "q", "R": "e", "START": "Return", "UP": "Up", "DOWN": "Down",
       "LEFT": "Left", "RIGHT": "Right", "FFWD": "space"}
# where things are on the 256x384 vertical window (bottom screen from y=192)
MENU_GREEN = ((8, 192 + 170), (150, 192 + 40), (150, 192 + 170))   # the overworld touch menu's green panel
FIGHT_RED = ((60, 192 + 78), (200, 192 + 78))   # the battle menu's FIGHT button, left and right of its icon
TOUCH = {"pokedex": (43, 48), "pokemon": (43, 90), "bag": (43, 128), "save": (123, 90), "fight": (128, 90)}


def png_pixels(path):
    """(w, h, rows of RGB bytes) of an 8-bit RGB or RGBA PNG, without PIL"""
    d = open(path, "rb").read(); o = 8; idat = b""; w = h = ct = 0
    while o < len(d):
        n, t = struct.unpack(">I4s", d[o:o + 8]); c = d[o + 8:o + 8 + n]; o += 12 + n
        if t == b"IHDR":
            w, h, bd, ct = struct.unpack(">IIBB", c[:10])
        elif t == b"IDAT":
            idat += c
    bpp = {2: 3, 6: 4}[ct]; raw = zlib.decompress(idat); rows = []; prev = bytearray(w * bpp); s = w * bpp + 1
    for y in range(h):
        f = raw[y * s]; line = bytearray(raw[y * s + 1:(y + 1) * s])
        for i in range(len(line)):
            a = line[i - bpp] if i >= bpp else 0; b = prev[i]; c = prev[i - bpp] if i >= bpp else 0
            if f == 1: line[i] = (line[i] + a) & 255
            elif f == 2: line[i] = (line[i] + b) & 255
            elif f == 3: line[i] = (line[i] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c; pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(bytes(line) if bpp == 3 else bytes(v for k, v in enumerate(line) if k % 4 != 3)); prev = line
    return w, h, rows


def pixel(path, xy):
    w, h, rows = png_pixels(path); x, y = xy
    if x >= w or y >= h:
        return (0, 0, 0)
    return tuple(rows[y][3 * x:3 * x + 3])


def mean_rgb(path, box):
    w, h, rows = png_pixels(path); x0, y0, x1, y1 = box; t = [0, 0, 0]; n = 0
    for y in range(y0, min(y1, h)):
        r = rows[y]
        for x in range(x0, min(x1, w)):
            t[0] += r[3 * x]; t[1] += r[3 * x + 1]; t[2] += r[3 * x + 2]; n += 1
    return tuple(v / max(n, 1) for v in t)


def top_diff(p, q, box=(0, 40, 256, 192)):
    """mean absolute difference per channel of two shots in the top screen below the map's name sign: under 1 for the
    same spot (an NPC's step is small), about 20 when the map has scrolled one tile"""
    _, _, a = png_pixels(p); _, _, b = png_pixels(q); x0, y0, x1, y1 = box; t = n = 0
    for y in range(y0, y1):
        ra, rb = a[y], b[y]
        for i in range(3 * x0, 3 * x1):
            t += abs(ra[i] - rb[i]); n += 1
    return t / max(n, 1)


class Session:
    """one container: the game in it, started from OUT/<name>/ with the save at OUT/save/sg.sav"""
    def __init__(self, a, name, wide=0, window=(256, 384), layout="vertical", keys="", shots="", env=None, save="save", pad=None):
        self.a = a; self.name = "fdx-sgl-play-%s-%d" % (name, os.getpid()); self.dir = os.path.join(a.out, name)
        if os.path.exists(self.dir):
            shutil.rmtree(self.dir)
        os.makedirs(self.dir)
        for f in os.listdir(a.game):
            if f.startswith(PROG) or f == "firmware.bin":
                shutil.copy2(os.path.join(a.game, f), self.dir)
        # the game's settings for a small software-rendered window (InternalResolutionScale=1: the default 10 renders
        # at ten times the DS's size); the rest of the file is the game's own defaults, written at its first start
        with open(os.path.join(self.dir, "sim_config.ini"), "w") as f:
            f.write("[General]\nInternalResolutionScale=1\nWindowHeight=%d\nWindowWidth=%d\nFullScreen=false\n"
                    "MasterVolume=64\nScreenLayout=%s\nSwapScreens=false\nVsyncInterval=1\nCapFrameRate=true\n" % (window[1], window[0], layout))
        with open(os.path.join(self.dir, "fulldex-native.ini"), "w") as f:
            f.write("Wide=%d\nFps60=1\n" % wide)
        self.window = window
        cmd = ["docker", "run", "-d", "--name", self.name, "-v", "%s:/in/rom.nds:ro" % a.rom, "-v", "%s:/game" % self.dir,
               "-v", "%s:/save" % os.path.join(a.out, save), "-e", "FULLDEX_ROM=/in/rom.nds", "-e", "FULLDEX_SAVE=/save/sg.sav"]
        # (an empty FULLDEX_KEYS or FULLDEX_SHOT is left out, not set empty)
        cmd += ["-e", "FULLDEX_KEYS=" + keys] if keys else []
        cmd += ["-e", "FULLDEX_SHOT=" + shots] if shots else []
        for k, v in (env or {}).items():
            cmd += ["-e", "%s=%s" % (k, v)]
        prog = ([a.box] if a.box else []) + ["/game/" + PROG]
        start = ""
        if pad:
            # the virtual pad (vpad.c) before the game: SDL finds it at its start. --privileged gives /dev/uinput; with
            # no udev the new event node is made here from sysfs
            shutil.copy2(pad, os.path.join(self.dir, "vpad"))
            cmd[3:3] = ["--privileged", "-e", "SDL_JOYSTICK_DISABLE_UDEV=1"]
            start = ("/game/vpad /tmp/pad.fifo >/game/vpad.txt 2>&1 & sleep 1; n=$(sed -n 's#^vpad /dev/input/##p' /game/vpad.txt); "
                     "[ -e /dev/input/$n ] || mknod /dev/input/$n c $(tr ':' ' ' < /sys/class/input/$n/dev); ")
        cmd += [a.image, "sh", "-c", start + "run_headless.sh -k -d /game -l /game/log.txt -- %s >/tmp/k.txt; sleep infinity" % " ".join(prog)]
        subprocess.check_call(cmd, stdout=subprocess.DEVNULL)
        self.win = None
        for _ in range(120):
            r = self.sh("xdotool search --name 'libntr Application' 2>/dev/null | head -1", check=False).strip()
            if r:
                self.win = r; break
            time.sleep(0.5)
        if not self.win:
            raise SystemExit("FAIL: the game's window did not appear; see %s/log.txt" % self.dir)
        self.sh("xdotool windowfocus %s" % self.win, check=False)

    def sh(self, s, check=True):
        r = subprocess.run(["docker", "exec", "-e", "DISPLAY=:90", self.name, "sh", "-c", s], stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, text=True)
        if check and r.returncode:
            raise RuntimeError("%s: %s" % (s, r.stdout))
        return r.stdout

    def key(self, k, secs=0.1):
        # (the window loses X's input focus when the game changes maps, and with no window manager nothing gives it
        # back: focus it before each key)
        self.sh("xdotool windowfocus %s; xdotool keydown %s; sleep %s; xdotool keyup %s" % (self.win, KEY[k], secs, KEY[k]))

    def pad(self, b, ms=150):
        """a button of the virtual pad (vpad.c): A B X Y L R START SELECT UP DOWN LEFT RIGHT, held ms"""
        self.sh("echo '%s %d' > /tmp/pad.fifo; sleep %.2f" % (b, ms, ms / 1000 + 0.05))

    def touch(self, x, y, secs=0.15):
        """a tap on the bottom screen at DS coordinates (the mouse is the stylus)"""
        self.sh("xdotool mousemove --window %s %d %d mousedown 1; sleep %s; xdotool mouseup 1" % (self.win, x, 192 + y, secs))

    def shot(self, label):
        p = os.path.join(self.a.out, "%s.png" % label)
        self.sh("import -window %s PNG24:/game/.shot.png" % self.win)
        shutil.copyfile(os.path.join(self.dir, ".shot.png"), p)
        return p

    def wait_file(self, rel, secs):
        t = time.time() + secs
        while time.time() < t:
            if os.path.exists(os.path.join(self.dir, rel)):
                return True
            time.sleep(0.5)
        return False

    def is_menu(self, p):
        for xy in MENU_GREEN:
            r, g, b = pixel(p, xy)
            if not (r < 60 and g > 170 and 80 < b < 150):
                return False
        return True

    def is_battle(self, p):
        for xy in FIGHT_RED:
            r, g, b = pixel(p, xy)
            if not (r > 200 and g < 100 and b < 100):
                return False
        return True

    def alive(self):
        return self.sh("ps -eo comm | grep -q '^fulldex-native' && echo up || echo down", check=False).strip() == "up"

    def stop(self):
        """True when the game was still running (no crash) when stopped. The libsim has no quit a headless run can
        reach (fdquit.txt is not read, SIGINT and SIGTERM are ignored, the pause menu is not on a key), so the
        container is removed; the game writes its save when the player saves, which the reload step checks."""
        up = self.alive()
        subprocess.run(["docker", "rm", "-f", self.name], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        return up


class Checklist:
    def __init__(self, a):
        self.a = a; self.res = []; self.out = open(os.path.join(a.out, "results.txt"), "a")

    def report(self, step, ok, text):
        line = "%s %s: %s" % ("PASS" if ok else "FAIL", step, text)
        print(line, flush=True); self.out.write(line + "\n"); self.out.flush(); self.res.append(ok)

    def ppm(self, s, frame, label):
        """libsim's own shot of frame N (FULLDEX_SHOT) as OUT/label.png, by ImageMagick in the container"""
        src = "shot-%05d.ppm" % frame
        s.sh("convert /game/%s PNG24:/game/.c.png" % src)
        p = os.path.join(self.a.out, label + ".png"); shutil.copyfile(os.path.join(s.dir, ".c.png"), p)
        return p


def build_vpad(a):
    """vpad.c, static, for the run image's architecture, by the build image's zig (fdx-sgl-build: /opt/zig/zig)"""
    arch = subprocess.run(["docker", "image", "inspect", "-f", "{{.Architecture}}", a.image], capture_output=True, text=True).stdout.strip()
    target = {"arm64": "aarch64-linux-musl", "amd64": "x86_64-linux-musl"}.get(arch)
    out = os.path.join(a.out, "vpad-bin"); os.makedirs(out, exist_ok=True)
    if not target:
        return None
    r = subprocess.run(["docker", "run", "--rm", "-v", "%s:/src:ro" % HERE, "-v", "%s:/out" % out, a.build_image, "sh", "-c",
                        "cd /tmp && /opt/zig/zig cc -target %s -static -O2 /src/vpad.c -o /out/vpad" % target],
                       capture_output=True, text=True)
    if r.returncode:
        print("vpad build failed: %s" % (r.stdout + r.stderr)[-500:], flush=True); return None
    return os.path.join(out, "vpad")


def to_overworld(s, ck, label, secs=90, pad=False):
    """A on the keyboard (or the virtual pad) until the touch menu (the overworld) shows"""
    t = time.time() + secs
    while time.time() < t:
        p = s.shot(label)
        if s.is_menu(p):
            return p
        s.pad("A") if pad else s.key("A")
        time.sleep(1.0)
    return None


def battle(s, ck, prefix, run=False):
    """wait while FULLDEX_KEYS paces the player in the cave (PACE) until a wild battle starts, then fight it with the
    touch screen (FIGHT, then the first move; a tap or A for the text) until the overworld's touch menu is back"""
    t = time.time() + 150; found = None; n = 0
    while time.time() < t and not found:
        p = s.shot("%s-pace" % prefix); n += 1
        if s.is_battle(p):
            found = p
        else:
            time.sleep(0.7)
    if not found:
        ck.report(prefix, False, "no wild battle in 150 s of pacing in Union Cave"); return False
    s.shot("%s-1-start" % prefix)
    turns = 0; t = time.time() + 300; moves_shot = False
    while time.time() < t:
        p = s.shot("%s-turn" % prefix)
        if s.is_menu(p):
            break
        if s.is_battle(p):
            turns += 1
            if run or turns > 8:
                s.touch(128, 172); time.sleep(1.5); continue   # RUN
            s.touch(*TOUCH["fight"]); time.sleep(1.5)
            if not moves_shot:
                s.shot("%s-2-moves" % prefix); moves_shot = True
            # the lead (Flaaffy in the user's save): ThunderShock (bottom left) three times, then Tackle (top left),
            # which also hits the cave's Ground types
            s.touch(*((64, 130) if turns <= 3 else (64, 50))); time.sleep(1.0)
        else:
            # text, a level up, a new move: A and a tap; (128, 150) is Flee on the "Use next Pokemon?" screen
            s.key("A"); s.touch(128, 150); time.sleep(0.8)   # text, a level up, a new move: carry on
    end = s.shot("%s-3-end" % prefix)
    ok = s.is_menu(end) and s.alive()
    ck.report(prefix, ok, "wild battle met and fought to its end in %d turns (%s)" % (turns, "back in the overworld" if ok else "not back in the overworld"))
    return ok


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--game", required=True); ap.add_argument("--save", required=True); ap.add_argument("--out", required=True)
    ap.add_argument("--rom", default=ROM_DEFAULT); ap.add_argument("--image", default="fdx-sgl-box64")
    ap.add_argument("--box", default="/usr/bin/box64"); ap.add_argument("--docker-host")
    ap.add_argument("--build-image", default="fdx-sgl-build", help="the image with zig that builds vpad.c")
    ap.add_argument("--vpad", help="the virtual pad built from vpad.c for the run image's architecture (step pad)")
    ap.add_argument("--steps", default="boot,walk,battle,keys,menus,save,reload,pad,ffwd,wide,audio")
    a = ap.parse_args()
    if a.docker_host:
        os.environ["DOCKER_HOST"] = a.docker_host
    a.game = os.path.abspath(a.game); a.out = os.path.abspath(a.out); a.rom = os.path.abspath(a.rom)
    os.makedirs(os.path.join(a.out, "save"), exist_ok=True)
    shutil.copyfile(a.save, os.path.join(a.out, "save", "sg.sav"))
    steps = a.steps.split(","); ck = Checklist(a)
    sav = os.path.join(a.out, "save", "sg.sav")

    if any(x in steps for x in ("boot", "walk", "battle")):
        s = Session(a, "s1", keys=TO_CAVE + "," + PACE, shots="300,550,1100,1300,1500,1700,2140,2240,4200")
        if not s.wait_file("shot-00550.ppm", 120):
            ck.report("boot", False, "no frame 550 in 120 s"); s.stop(); return 1
        title = ck.ppm(s, 550, "boot-1-title")
        s.wait_file("shot-01100.ppm", 120)
        ow = ck.ppm(s, 1100, "boot-2-overworld")
        ck.report("boot", s.is_menu(ow) and mean_rgb(title, (0, 0, 256, 192))[0] > 40,
                  "title at frame 550 (top mean RGB %s), Continue, overworld with the touch menu at frame 1100" %
                  ", ".join("%.0f" % v for v in mean_rgb(title, (0, 0, 256, 192))))
        s.wait_file("shot-02240.ppm", 120); time.sleep(0.5)
        for i, f in enumerate((1300, 1500, 1700, 2240)):
            ck.ppm(s, f, "walk-%d-frame%d" % (i + 1, f))
        cave = s.shot("walk-5-cave")
        ck.report("walk", s.is_menu(cave) and mean_rgb(cave, (0, 0, 256, 192)) != mean_rgb(ow, (0, 0, 256, 192)),
                  "walked Route 32 to Union Cave (frames 1100-1800 by FULLDEX_KEYS), shots walk-1..5")
        if "battle" in steps:
            battle(s, ck, "battle")
        # the pacing ends at frame 4150: wait for it, and fight any battle it started after the first
        s.wait_file("shot-04200.ppm", 300); time.sleep(1)
        if s.is_battle(s.shot("pace-end")):
            battle(s, ck, "battle-extra", run=True)
        ck.report("s1-running", s.stop(), "the game ran with no crash to the end of session 1, then the container was removed (log %s/log.txt)" % s.dir)

    # The keyboard session. libsim takes the pad from FULLDEX_KEYS alone while that variable is set (even empty):
    # X key presses then reach SDL (SDL_EVENT_LOGGING shows SDL_KEYDOWN) but the game ignores them. So this session
    # has no FULLDEX_KEYS and no FULLDEX_SHOT, and everything in it is the keyboard and the mouse.
    if any(x in steps for x in ("keys", "menus", "save")):
        s = Session(a, "s2", keys="", shots="")
        time.sleep(8); ow = to_overworld(s, ck, "keys-0-boot", secs=120)
        ck.report("keys-boot", ow is not None, "title and Continue with A on the keyboard (z) only: %s" % (
            "the overworld's touch menu shows" if ow else "no overworld in 120 s"))
        p0 = s.shot("keys-1-door"); s.key("DOWN", 0.5); time.sleep(1.0); p1 = s.shot("keys-2-down")
        s.key("DOWN", 0.5); time.sleep(1.0); p2 = s.shot("keys-3-down")
        moved = top_diff(p0, p1) > 8 and top_diff(p1, p2) > 8
        ck.report("keys-walk", moved, "Down (keyboard) twice: the map scrolls, mean difference of the top screen %.0f, then %.0f" % (
            top_diff(p0, p1), top_diff(p1, p2)))
        if "menus" in steps:
            for i, m in enumerate(("pokemon", "bag", "pokedex")):
                s.touch(*TOUCH[m]); time.sleep(2.5)
                p = s.shot("menus-%d-%s" % (i + 1, m)); opened = not s.is_menu(p)
                for _ in range(8):
                    s.key("B"); time.sleep(1.5)
                    q = s.shot("menus-%d-%s-closed" % (i + 1, m))
                    if s.is_menu(q):
                        break
                closed = s.is_menu(q)
                ck.report("menus-" + m, opened and closed, "%s opened by a tap on the touch menu: %s; closed with B (keyboard x): %s" % (
                    m, "opened" if opened else "did not open", "back" if closed else "not back"))
        if "save" in steps:
            before = open(sav, "rb").read(); m0 = os.path.getmtime(sav)
            s.touch(*TOUCH["save"]); time.sleep(2.5); s.shot("save-1-prompt")
            s.key("A"); time.sleep(2.0); s.shot("save-2-yes")
            s.key("A"); time.sleep(1.0)
            for _ in range(30):
                time.sleep(1.0)
                if open(sav, "rb").read() != before:
                    break
            time.sleep(4); p = s.shot("save-3-saved")
            for _ in range(6):
                if s.is_menu(p):
                    break
                s.key("B"); time.sleep(1.2); p = s.shot("save-4-back")
            after = open(sav, "rb").read()
            diff = sum(1 for x, y in zip(before, after) if x != y)
            ck.report("save", after != before and s.is_menu(p), "Save by a tap, YES and the confirm by A: %s, %d bytes differ (mtime %+.0f s), back in the overworld: %s" % (
                sav, diff, os.path.getmtime(sav) - m0, s.is_menu(p)))
        ck.report("s2-running", s.stop(), "no crash in the keyboard session")

    if "reload" in steps:
        # a new container from the saved file: Continue must land two steps below the Pokemon Center's door, where the
        # keyboard session saved, not at the door where the starting save stands
        s = Session(a, "s3", keys="", shots="")
        time.sleep(8); q = to_overworld(s, ck, "reload-1-overworld", secs=120)
        if q:
            time.sleep(3); q = s.shot("reload-2-overworld")   # after the fade-in and the map's name sign
        saved = os.path.join(a.out, "keys-3-down.png"); door = os.path.join(a.out, "keys-1-door.png")
        if q and os.path.exists(saved):
            ds, dd = top_diff(q, saved), top_diff(q, door)
            # (the light of the time of day can change between the sessions, so the test is relative)
            ck.report("reload", ds < dd / 2, "new container, Continue: the view is the saved spot two tiles below the door (difference %.1f from the saved spot, %.1f from the door)" % (ds, dd))
        else:
            ck.report("reload", False, "no overworld after Continue" if not q else "no keys-3-down.png to compare with")
        ck.report("s3-running", s.stop(), "no crash in the reload session")

    if "pad" in steps:
        # a game controller: vpad.c's uinput Xbox 360 pad, built by the build image's zig (a.vpad), no keyboard
        if not a.vpad:
            a.vpad = build_vpad(a)
        if not a.vpad or not os.path.exists(a.vpad):
            ck.report("pad", False, "no vpad binary (--vpad); build it from vpad.c")
        else:
            os.makedirs(os.path.join(a.out, "save-pad"), exist_ok=True)
            shutil.copyfile(a.save, os.path.join(a.out, "save-pad", "sg.sav"))
            s = Session(a, "pad", save="save-pad", pad=a.vpad)
            time.sleep(8); ow = to_overworld(s, ck, "pad-0-boot", secs=120, pad=True)
            p0 = s.shot("pad-1-door"); s.pad("DOWN", 500); time.sleep(1.0); p1 = s.shot("pad-2-down")
            s.touch(*TOUCH["pokemon"]); time.sleep(2.5); opened = not s.is_menu(s.shot("pad-3-party"))
            closed = False
            for _ in range(4):
                s.pad("B"); time.sleep(1.5)
                if s.is_menu(s.shot("pad-4-closed")):
                    closed = True; break
            moved = top_diff(p0, p1)
            dev = open(os.path.join(s.dir, "vpad.txt")).read().strip() if os.path.exists(os.path.join(s.dir, "vpad.txt")) else "?"
            ck.report("pad", ow is not None and moved > 8 and opened and closed,
                      "%s: A through the title and Continue: %s; D-pad Down moves (difference %.0f); B closes the party screen: %s" % (
                          dev, "overworld" if ow else "no overworld", moved, closed))
            ck.report("pad-running", s.stop(), "no crash in the controller session")

    if "wide" in steps:
        # Wide=1 shows the top screen only, widened to the window (16:9 here); the bottom screen is not drawn, so
        # this session only looks: the route to the cave, then pacing until a battle, shots every 100 frames
        os.makedirs(os.path.join(a.out, "save-wide"), exist_ok=True)
        shutil.copyfile(a.save, os.path.join(a.out, "save-wide", "sg.sav"))
        frames = list(range(1100, 4300, 100))
        s = Session(a, "wide", wide=1, window=(456, 256), keys=TO_CAVE + "," + PACE, save="save-wide",
                    shots=",".join(str(f) for f in frames))
        s.wait_file("shot-%05d.ppm" % frames[-1], 400); time.sleep(1)
        battle_at = None
        for f in frames:
            p = ck.ppm(s, f, "wide-%05d" % f)
            w, h, rows = png_pixels(p)
            if f == 1100:
                side = mean_rgb(p, (0, 0, 60, h)); mid = mean_rgb(p, (198, 0, 258, h))
                ck.report("wide-overworld", w > 300 and sum(side) > 60 and sum(mid) > 60,
                          "Wide=1, %dx%d window: the map fills the wide view (mean RGB of the leftmost 60 columns %s, middle %s)" % (
                              w, h, ", ".join("%.0f" % v for v in side), ", ".join("%.0f" % v for v in mid)))
            # the battle menu: the game wants the touch screen, and the one view shows the bottom screen at 4:3
            if battle_at is None and f > 2240:
                if all(pixel(p, (w // 2 + dx, 100))[0] > 200 and pixel(p, (w // 2 + dx, 100))[1] < 100 for dx in (-100, 100)):
                    battle_at = f
        if battle_at:
            # the battle scene before the menu: drawn across the wide view (the columns left of the 4:3 area lit)
            wide_f = None
            for f in frames:
                if 2240 < f < battle_at:
                    p = os.path.join(a.out, "wide-%05d.png" % f); w, h, rows = png_pixels(p)
                    if sum(mean_rgb(p, (0, 40, 50, h - 80))) > 60 and sum(mean_rgb(p, (w - 50, 40, w, h - 80))) > 60:
                        wide_f = f
            q = os.path.join(a.out, "wide-%05d.png" % battle_at); w, h, rows = png_pixels(q)
            black = sum(mean_rgb(q, (0, 0, 50, h))) < 15
            ck.report("wide-battle", wide_f is not None, "the battle scene is drawn wide at frame %s (wide-%s.png); the battle menu (frame %d) shows the bottom screen alone at 4:3%s" % (
                wide_f, "%05d" % wide_f if wide_f else "-", battle_at, " with black sides" if black else ""))
        else:
            ck.report("wide-battle", False, "no battle seen in the wide session's shots (wide-*.png)")
        ck.report("wide-running", s.stop(), "no crash in the wide session")

    if "ffwd" in steps:
        # game frames per second of wall time from the "frame N" lines the game writes to fdboot.txt every 600
        # frames: one interval at normal speed, then one with the fast forward key held (Space, FrameCapKey=32), then
        # one after a press of the toggle (Tab, FrameCapToggleKey=9). The session has no FULLDEX_KEYS (the game ignores
        # keyboard keys while it is set), so it boots with A on the keyboard.
        os.makedirs(os.path.join(a.out, "save-ffwd"), exist_ok=True)
        shutil.copyfile(a.save, os.path.join(a.out, "save-ffwd", "sg.sav"))
        s = Session(a, "ffwd", save="save-ffwd")
        time.sleep(8); to_overworld(s, ck, "ffwd-0-boot", secs=120)
        boot = os.path.join(s.dir, "fdboot.txt")
        def frame_line(after, secs=120):
            """the wall time when a "frame N" line with N > after appears, and N"""
            t = time.time() + secs
            while time.time() < t:
                ns = [int(l.split()[1]) for l in open(boot).read().split("\n") if l.startswith("frame ") and l.split()[1].isdigit()]
                if ns and ns[-1] > after:
                    return time.time(), ns[-1]
                time.sleep(0.05)
            return time.time(), after
        def last():
            ns = [int(l.split()[1]) for l in open(boot).read().split("\n") if l.startswith("frame ") and l.split()[1].isdigit()]
            return ns[-1] if ns else 0
        t0, f0 = frame_line(last()); t1, f1 = frame_line(f0)
        s.sh("xdotool windowfocus %s; xdotool keydown space" % s.win); t2, f2 = frame_line(f1); t3, f3 = frame_line(f2)
        s.sh("xdotool keyup space")
        s.sh("xdotool windowfocus %s; xdotool key Tab" % s.win)
        t4, f4 = frame_line(f3); t5, f5 = frame_line(f4)
        s.sh("xdotool windowfocus %s; xdotool key Tab" % s.win)
        s.shot("ffwd-1-after")
        n = (f1 - f0) / (t1 - t0); h = (f3 - f2) / max(t3 - t2, 1e-3); tg = (f5 - f4) / max(t5 - t4, 1e-3)
        ck.report("ffwd", max(h, tg) > n * 1.5 and s.alive(),
                  "game frames a second: %.0f normal (frames %d-%d); %.0f with Space held (x%.1f, frames %d-%d); %.0f after Tab (x%.1f)" % (
                      n, f0, f1, h, h / n, f2, f3, tg, tg / n))
        ck.report("ffwd-running", s.stop(), "no crash in the fast forward session")

    if "audio" in steps:
        s = Session(a, "audio", keys=BOOT, shots="1100",
                    env={"SDL_AUDIODRIVER": "disk", "SDL_DISKAUDIOFILE": "/game/audio.raw"})
        s.wait_file("shot-01100.ppm", 120); time.sleep(6)
        ck.report("audio-running", s.stop(), "no crash in the audio session")
        raw = open(os.path.join(s.dir, "audio.raw"), "rb").read() if os.path.exists(os.path.join(s.dir, "audio.raw")) else b""
        n = len(raw) // 2; v = struct.unpack("<%dh" % n, raw[:2 * n]) if n else ()
        nz = sum(1 for x in v if abs(x) > 64); peak = max((abs(x) for x in v), default=0)
        ck.report("audio", nz > n // 20 and peak > 1000, "SDL disk audio: %d bytes, %d of %d samples above 64, peak %d" % (len(raw), nz, n, peak))

    print("%d of %d checks pass; evidence in %s" % (sum(ck.res), len(ck.res), a.out))
    return 0 if all(ck.res) else 1


if __name__ == "__main__":
    sys.exit(main())

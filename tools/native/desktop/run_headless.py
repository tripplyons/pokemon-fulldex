#!/usr/bin/env python3
"""run_headless.py -- run a native HeartGold / SoulSilver built with FullDex's desktop kit (hgss_build_desktop.py) with no
window on screen, with keys, touches, real SDL key events and a virtual game controller from a script, and keep its
pictures, sound and logs. (A copy of tools/mac/hgss/run_headless.py, for upstream's Mac kit, with the desktop kit's
own hooks added: fd_desktop.cpp.)

    python3 tools/native/desktop/run_headless.py --game WORK/out/fulldex-native-heartgold --rom ROM --run DIR
        [--save FILE | --save-from FILE] [--keys SPEC | --keys-file FILE] [--shots 60,300,...] [--until FRAME]
        [--seconds N] [--audio FILE] [--ini KEY=VALUE ...] [--png] [--sdl-keys SPEC] [--pad SPEC] [--layout L]
        [--window WxH]

The program is copied anew into DIR (its settings, sim_config.ini and fulldex-native.ini, stay there; nothing of the
user's is read or written) and started there with:

  FULLDEX_HIDDEN=1     the window is made hidden (fd_desktop.cpp): nothing shows on screen, OpenGL
                       still draws, and FULLDEX_SHOT reads the pictures back
  FULLDEX_ROM, FULLDEX_SAVE   the ROM and the save file (--save: used and written in place; --save-from: copied to
                       DIR/game.sav first, so the source is never written)
  FULLDEX_KEYS         --keys: "A-B:NAME" holds a key from frame A to frame B (NAME: A B X Y L R START SELECT UP DOWN
                       LEFT RIGHT), "A-B:Tx.y" touches the bottom screen at (x, y); items separated by commas. A frame
                       is one SIM_Render (one DS frame). --keys-file: the same, one item a line, "#" comments
  FULLDEX_SHOT         --shots: the frames to keep as DIR/shot-NNNNN.ppm (both screens); --png makes PNG copies
  SDL_AUDIODRIVER      disk, writing the sound to --audio (16-bit stereo PCM as the game plays it), or dummy. The
                       Mac's own sound device and settings are not touched.

  FULLDEX_SDL_KEYS     --sdl-keys: "A-B:NAME" real SDL key events (SDL's key names: X, Return, Left Shift, Up),
                       through the program's own keyboard mapping
  FULLDEX_SDL_PAD      --pad: "A-B:NAME" a virtual game controller holding SDL's button NAME (a b x y start back
                       dpup ... rightshoulder) or axis (righttrigger, leftx+ ...), through FullDex's controller mapping
  FULLDEX_LAYOUT, FULLDEX_WINDOW   --layout (single: FullDex's view, the default; vertical: both screens) and
                       --window WxH (default 1280x720 in the single layout)

--ini KEY=VALUE sets a key in DIR/sim_config.ini [General] (for example CapFrameRate=false: no frame cap, the game
runs as fast as it can) or, for Wide and Fps60, in DIR/fulldex-native.ini.

The run ends when frame --until has been shot (DIR/fdquit.txt is then written, which asks the program to stop; when
it has not stopped 30 s later it is killed: the game saves only when the player saves), or after --seconds. Prints one line of results; exit status 0 when the program ended by itself or
by fdquit.txt (or took its last shot) with no crash, 1 otherwise. The program's output is DIR/out.log; DIR/fdhg.log is the game's own log,
DIR/fdboot.txt the start-up steps, DIR/perf.log the frame rate.
"""
import argparse, glob, os, shutil, signal, struct, subprocess, sys, time, zlib


def png(src):
    """DIR/shot-N.ppm as DIR/shot-N.png (no other tool needed); the number of distinct colours sampled"""
    d = open(src, "rb").read()
    head = d.split(maxsplit=4)   # P6 W H 255 pixels
    w, h = int(head[1]), int(head[2])
    px = d[len(d) - w * h * 3:]
    rows = b"".join(b"\x00" + px[y * w * 3:(y + 1) * w * 3] for y in range(h))
    def chunk(t, b):
        return struct.pack(">I", len(b)) + t + b + struct.pack(">I", zlib.crc32(t + b) & 0xFFFFFFFF)
    with open(src[:-4] + ".png", "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(rows, 6)) + chunk(b"IEND", b""))
    return len(set(px[i:i + 3] for i in range(0, len(px), 3 * 31)))


def set_ini(path, section, key, value):
    lines = open(path).read().split("\n") if os.path.exists(path) else []
    out, sec, done = [], None, False
    for l in lines:
        if l.startswith("[") and l.endswith("]"):
            if sec == section and not done:
                out.append("%s=%s" % (key, value)); done = True
            sec = l[1:-1]
        elif section is None or sec == section:
            if l.split("=", 1)[0] == key:
                if not done:
                    out.append("%s=%s" % (key, value)); done = True
                continue
        out.append(l)
    if not done:
        if section is not None and ("[%s]" % section) not in out:
            out.insert(0, "[%s]" % section)
            out.insert(1, "%s=%s" % (key, value))
        elif section is not None:
            i = out.index("[%s]" % section); out.insert(i + 1, "%s=%s" % (key, value))
        else:
            out.append("%s=%s" % (key, value))
    with open(path, "w") as f:
        f.write("\n".join(out).rstrip("\n") + "\n")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--game", required=True, help="the built program's folder (hgss_build_desktop.py's 'done' line)")
    ap.add_argument("--rom", required=True)
    ap.add_argument("--run", required=True, help="the folder to run in (made; the program is copied in anew)")
    ap.add_argument("--save", help="the save file, used and written in place")
    ap.add_argument("--save-from", help="a save file copied to RUN/game.sav first")
    ap.add_argument("--keys"); ap.add_argument("--keys-file")
    ap.add_argument("--shots", default="")
    ap.add_argument("--until", type=int, help="stop after this frame is shot (it is added to --shots)")
    ap.add_argument("--seconds", type=float, default=300)
    ap.add_argument("--audio", help="write the sound here (SDL's disk driver); else no sound device is opened")
    ap.add_argument("--ini", action="append", default=[], help="KEY=VALUE for the run folder's settings")
    ap.add_argument("--png", action="store_true")
    ap.add_argument("--sdl-keys", help="FULLDEX_SDL_KEYS: real SDL key events")
    ap.add_argument("--pad", help="FULLDEX_SDL_PAD: a virtual game controller")
    ap.add_argument("--layout", help="FULLDEX_LAYOUT: single, vertical, horizontal or large")
    ap.add_argument("--window", help="FULLDEX_WINDOW: the window's size, WxH")
    a = ap.parse_args()
    game, run = os.path.abspath(a.game), os.path.abspath(a.run)
    exe = [f for f in os.listdir(game) if f.startswith("fulldex-native-") and "." not in f]
    if len(exe) != 1:
        sys.exit("error: no fulldex-native-<game> program in %s" % game)
    exe = exe[0]
    os.makedirs(run, exist_ok=True)
    for f in glob.glob(os.path.join(run, "shot-*")) + [os.path.join(run, n) for n in
              ("fdquit.txt", "fdboot.txt", "fdhg.log", "perf.log", "out.log", "shotregs.txt", exe)]:
        if os.path.exists(f):
            os.remove(f)   # (a signed program copied over a running copy's file is killed by macOS: remove first)
    for f in os.listdir(game):
        shutil.copy2(os.path.join(game, f), os.path.join(run, f))
    save = os.path.abspath(a.save) if a.save else os.path.join(run, "game.sav")
    if a.save_from:
        shutil.copyfile(a.save_from, save); os.chmod(save, 0o644)
    for kv in a.ini:
        k, v = kv.split("=", 1)
        if k in ("Wide", "Fps60"):
            set_ini(os.path.join(run, "fulldex-native.ini"), None, k, v)
        else:
            set_ini(os.path.join(run, "sim_config.ini"), "General", k, v)
    keys = a.keys or ""
    if a.keys_file:
        keys = ",".join(l.split("#")[0].strip() for l in open(a.keys_file) if l.split("#")[0].strip())
    shots = [s for s in a.shots.split(",") if s]
    if a.until and str(a.until) not in shots:
        shots.append(str(a.until))
    env = dict(os.environ, FULLDEX_HIDDEN="1", FULLDEX_ROM=os.path.abspath(a.rom), FULLDEX_SAVE=save)
    if keys:
        env["FULLDEX_KEYS"] = keys
    if shots:
        env["FULLDEX_SHOT"] = ",".join(shots)
    for k, v in (("FULLDEX_SDL_KEYS", a.sdl_keys), ("FULLDEX_SDL_PAD", a.pad), ("FULLDEX_LAYOUT", a.layout),
                 ("FULLDEX_WINDOW", a.window)):
        if v:
            env[k] = v
    if a.audio:
        env.update(SDL_AUDIODRIVER="disk", SDL_DISKAUDIOFILE=os.path.abspath(a.audio))
    else:
        env["SDL_AUDIODRIVER"] = "dummy"
    t0 = time.time()
    with open(os.path.join(run, "out.log"), "w") as log:
        p = subprocess.Popen(["./" + exe], cwd=run, env=env, stdout=log, stderr=subprocess.STDOUT,
                             stdin=subprocess.DEVNULL)
    last = os.path.join(run, "shot-%05d.ppm" % a.until) if a.until else None
    how = "timeout"
    while time.time() - t0 < a.seconds:
        if p.poll() is not None:
            how = "ended"; break
        if last and os.path.exists(last):
            time.sleep(0.5)
            open(os.path.join(run, "fdquit.txt"), "w").close()
            try:
                p.wait(30); how = "fdquit"
            except subprocess.TimeoutExpired:
                how = "fdquit-timeout"
            break
        time.sleep(0.5)
    if p.poll() is None:
        p.send_signal(signal.SIGKILL); p.wait()
    rc = p.returncode
    made = sorted(glob.glob(os.path.join(run, "shot-*.ppm")))
    cols = {os.path.basename(s): png(s) for s in made} if a.png else {}
    out = open(os.path.join(run, "out.log"), errors="replace").read()
    crash = rc is not None and rc < 0 and how not in ("timeout", "fdquit-timeout") or "Terminating app" in out \
        or "Assertion failed" in out
    print("run: %s after %.1f s, exit %s, %d shots%s, save %s (%d bytes)%s" % (
        how, time.time() - t0, rc, len(made), (" " + " ".join("%s:%d" % kv for kv in cols.items())) if cols else "",
        save, os.path.getsize(save) if os.path.exists(save) else -1, ", CRASH" if crash else ""))
    # (the program does not always end on fdquit.txt; it is stopped then, and a run that took its last shot with no
    # crash counts as passed)
    sys.exit(0 if how in ("ended", "fdquit", "fdquit-timeout") and not crash else 1)


if __name__ == "__main__":
    main()

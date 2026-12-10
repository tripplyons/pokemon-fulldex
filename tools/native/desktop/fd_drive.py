#!/usr/bin/env python3
"""fd_drive.py: drive a running native HeartGold or SoulSilver (built by hgss_build_desktop.py) step by step, so a
test can look at the screen and react to it instead of pressing keys at fixed frames.

    fd_drive.py start --game DIR --rom ROM --run RUN [--save-from SAVE] [--audio FILE] [--ini K=V] [--layout L]
    fd_drive.py do --run RUN "key A 6" "wait 60" "shot title"     (waits until the game has done them)
    fd_drive.py stop --run RUN                                     (quits; kills it if it does not end)

'start' runs the program as run_headless.py does (FULLDEX_HIDDEN=1: no window on screen; SDL's dummy audio driver,
or the disk driver with --audio) with FULLDEX_CTL=RUN/ctl, and returns once the game reads commands. 'do' writes one
command file (fd_desktop.cpp's FULLDEX_CTL commands: key NAME N, touch X Y N, sdlkey NAME N, pad NAME N, shot NAME,
wait N, quit) and waits for the game's ack; each 'shot NAME' becomes RUN/ctl/NAME.ppm and NAME.png, and 'do' prints
the frame and the shots. Touch coordinates are DS pixels of the bottom screen.

As a module: Game(run).do("key A 6", "wait 30", "shot x") returns the frame and the shot paths.
"""
import argparse, os, shutil, signal, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import run_headless   # (png, set_ini)


def start(a):
    game, run = os.path.abspath(a.game), os.path.abspath(a.run)
    exe = [f for f in os.listdir(game) if f.startswith("fulldex-native-") and "." not in f]
    if len(exe) != 1:
        sys.exit("error: no fulldex-native-<game> program in %s" % game)
    exe = exe[0]
    os.makedirs(run, exist_ok=True)
    ctl = os.path.join(run, "ctl")
    shutil.rmtree(ctl, ignore_errors=True)
    os.makedirs(ctl)
    for n in ("fdquit.txt", "out.log", exe):
        if os.path.exists(os.path.join(run, n)):
            os.remove(os.path.join(run, n))
    for f in os.listdir(game):
        shutil.copy2(os.path.join(game, f), os.path.join(run, f))
    save = os.path.join(run, "game.sav")
    if a.save_from:
        shutil.copyfile(a.save_from, save)
        os.chmod(save, 0o644)
    for kv in a.ini:
        k, v = kv.split("=", 1)
        run_headless.set_ini(os.path.join(run, "sim_config.ini"), "General", k, v)
    env = dict(os.environ, FULLDEX_HIDDEN="1", FULLDEX_ROM=os.path.abspath(a.rom), FULLDEX_SAVE=save, FULLDEX_CTL=ctl)
    if a.layout:
        env["FULLDEX_LAYOUT"] = a.layout
    if a.window:
        env["FULLDEX_WINDOW"] = a.window
    if a.audio:
        env.update(SDL_AUDIODRIVER="disk", SDL_DISKAUDIOFILE=os.path.abspath(a.audio))
    else:
        env["SDL_AUDIODRIVER"] = "dummy"
    log = open(os.path.join(run, "out.log"), "w")
    p = subprocess.Popen(["./" + exe], cwd=run, env=env, stdout=log, stderr=subprocess.STDOUT,
                         stdin=subprocess.DEVNULL, start_new_session=True)
    open(os.path.join(run, "pid"), "w").write("%d\n" % p.pid)
    g = Game(run)
    frame, _ = g.do("wait 1")
    print("started pid %d, frame %d" % (p.pid, frame))


class Game:
    def __init__(self, run):
        self.run = os.path.abspath(run)
        self.ctl = os.path.join(self.run, "ctl")

    def alive(self):
        try:
            pid = int(open(os.path.join(self.run, "pid")).read())
            os.kill(pid, 0)
            return pid
        except (OSError, ValueError):
            return 0

    def ack(self):
        try:
            n, f = open(os.path.join(self.ctl, "ack")).read().split()
            return int(n), int(f)
        except (OSError, ValueError):
            return 0, 0

    def do(self, *cmds, timeout=600):
        done0, _ = self.ack()
        shots = [c.split()[1] for c in cmds if c.startswith("shot ")]
        for s in shots:
            for ext in (".ppm", ".png"):
                if os.path.exists(os.path.join(self.ctl, s + ext)):
                    os.remove(os.path.join(self.ctl, s + ext))
        tmp = os.path.join(self.ctl, "cmd.tmp")
        open(tmp, "w").write("\n".join(cmds) + "\n")
        os.rename(tmp, os.path.join(self.ctl, "cmd"))
        t0 = time.time()
        while True:
            n, f = self.ack()
            if n > done0 and all(os.path.exists(os.path.join(self.ctl, s + ".ppm")) for s in shots):
                break
            if not self.alive():
                raise SystemExit("error: the game is not running (see %s/out.log)" % self.run)
            if time.time() - t0 > timeout:
                raise SystemExit("error: no ack in %d s" % timeout)
            time.sleep(0.05)
        time.sleep(0.1)   # (the picture's file is complete)
        paths = []
        for s in shots:
            p = os.path.join(self.ctl, s + ".ppm")
            run_headless.png(p)
            paths.append(p[:-4] + ".png")
        return f, paths


def stop(a):
    g = Game(a.run)
    pid = g.alive()
    if not pid:
        print("not running")
        return
    open(os.path.join(g.ctl, "cmd"), "w").write("quit\n")
    for _ in range(100):
        if not g.alive():
            break
        time.sleep(0.1)
    if g.alive():
        os.kill(pid, signal.SIGKILL)
        print("killed pid %d" % pid)
    else:
        print("ended pid %d" % pid)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="what", required=True)
    s = sub.add_parser("start")
    s.add_argument("--game", required=True)
    s.add_argument("--rom", required=True)
    s.add_argument("--run", required=True)
    s.add_argument("--save-from")
    s.add_argument("--audio")
    s.add_argument("--ini", action="append", default=[])
    s.add_argument("--layout")
    s.add_argument("--window")
    d = sub.add_parser("do")
    d.add_argument("--run", required=True)
    d.add_argument("--timeout", type=int, default=600)
    d.add_argument("cmds", nargs="+")
    t = sub.add_parser("stop")
    t.add_argument("--run", required=True)
    a = ap.parse_args()
    if a.what == "start":
        start(a)
    elif a.what == "do":
        f, paths = Game(a.run).do(*a.cmds, timeout=a.timeout)
        print("frame %d%s" % (f, "".join(" " + p for p in paths)))
    else:
        stop(a)


if __name__ == "__main__":
    main()

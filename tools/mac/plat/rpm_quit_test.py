#!/usr/bin/env python3
"""rpm_quit_test.py -- check that the hidden native Renegade Platinum game on this Mac stops cleanly when asked.

    python3 tools/mac/plat/rpm_quit_test.py --game WORK/out-mac/fulldex-native-platinum --rom ROM --save SAV \
        --run DIR [--how fdquit|SIGTERM|SIGINT|all] [--frames N] [--png]

For each way: copies the program folder into DIR/<how>, copies SAV there as rp.sav, starts the program with no window
(FULLDEX_HIDDEN=1, SDL_AUDIODRIVER=dummy), lets it run N presented frames (RPM_CTL "wait"), presses START and A to
reach the save's Continue screen, takes a screenshot, then asks it to stop: writes DIR/<how>/fdquit.txt or sends the
signal. Passes when the program exits with status 0 within 30 s and rp.sav is byte-identical to SAV (the game saves
only when the player saves). The game must run outside the agent sandbox (inside it, exit 139 at GL start).
Prints one line per way; exit status 0 when every way passed.
"""
import argparse, hashlib, os, shutil, signal, subprocess, sys, time


def sha1(p):
    return hashlib.sha1(open(p, "rb").read()).hexdigest() if os.path.exists(p) else None


def one(a, how):
    run = os.path.join(os.path.abspath(a.run), how)
    shutil.rmtree(run, ignore_errors=True)
    shutil.copytree(a.game, run)
    save = os.path.join(run, "rp.sav")
    shutil.copyfile(a.save, save)
    ctl = os.path.join(run, "ctl.txt")
    open(ctl, "w").write("wait %d\nkey START 6\nwait 90\nkey A 6\nwait 150\nshot %s\nwait 30\n"
                         % (a.frames, os.path.join(run, "before-quit.ppm")))
    env = dict(os.environ, FULLDEX_HIDDEN="1", RPM_CTL=ctl, FULLDEX_ROM=os.path.abspath(a.rom), FULLDEX_SAVE=save,
               SDL_AUDIODRIVER="dummy")
    exe = os.path.join(run, os.path.basename(os.path.normpath(a.game)))
    out = open(os.path.join(run, "out.log"), "w")
    t0 = time.time()
    p = subprocess.Popen([exe], cwd=run, env=env, stdout=out, stderr=subprocess.STDOUT)
    log = ctl + ".log"
    deadline = t0 + 240
    while time.time() < deadline and p.poll() is None:
        if os.path.exists(log) and "done wait 30" in open(log).read():
            break
        time.sleep(0.5)
    if p.poll() is not None:
        print("%s: FAIL, the program ended by itself before the quit (exit %s)" % (how, p.returncode))
        return False
    ran = time.time() - t0
    t1 = time.time()
    if how == "fdquit":
        open(os.path.join(run, "fdquit.txt"), "w").close()
    else:
        p.send_signal(getattr(signal, how))
    try:
        rc = p.wait(30)
    except subprocess.TimeoutExpired:
        p.kill(); p.wait()
        rc = "timeout (killed, %s)" % p.returncode
    took = time.time() - t1
    same = sha1(save) == sha1(a.save)
    text = open(os.path.join(run, "out.log"), errors="replace").read()
    asked = [l for l in text.splitlines() if l.startswith("rpm: quit asked")]
    ok = rc == 0 and same
    print("%s: %s, exit %s %.1f s after the request (ran %.1f s first), %s, save %s (%s), shot %s" % (
        how, "pass" if ok else "FAIL", rc, took, ran, asked[0] if asked else "no 'quit asked' line",
        "unchanged" if same else "CHANGED", sha1(save), os.path.exists(os.path.join(run, "before-quit.ppm"))))
    return ok


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--game", required=True, help="the program folder (out-mac/fulldex-native-platinum)")
    ap.add_argument("--rom", required=True)
    ap.add_argument("--save", required=True, help="a save to start from (not changed)")
    ap.add_argument("--run", required=True, help="a folder for the runs")
    ap.add_argument("--how", default="all", choices=["fdquit", "SIGTERM", "SIGINT", "all"])
    ap.add_argument("--frames", type=int, default=240, help="frames to run before START")
    a = ap.parse_args()
    a.game = os.path.abspath(a.game)
    hows = ["fdquit", "SIGTERM", "SIGINT"] if a.how == "all" else [a.how]
    ok = all([one(a, h) for h in hows])
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()

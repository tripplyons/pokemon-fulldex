#!/usr/bin/env python3
"""A check, on GitHub's Macs, that the Mac builders of the native Platinum and HeartGold / SoulSilver compile and link
the game with the Mac kit: their steps run without a ROM (no ROM is ever on GitHub), the game's public source
downloaded at its pin as on a player's Mac. The program made is only checked, never kept or uploaded.

    mac_decomp_check.py platinum|heartgold|soulsilver BUILDERS KIT WORK
"""
import atexit, glob, os, re, subprocess, sys

game, builders, kit, work = sys.argv[1], os.path.abspath(sys.argv[2]), os.path.abspath(sys.argv[3]), os.path.abspath(sys.argv[4])
os.makedirs(work, exist_ok=True)

def errors():
    # (on failure: each error's place and message, once, never the code lines the compiler quotes under it)
    seen = set()
    for lg in glob.glob(os.path.join(work, "*_mac*.log")):
        for l in open(lg, errors="replace"):
            m = re.match(r"^(\S+?):(\d+):\d+: (error|fatal error): (.*)$", l.strip())
            if m and (m.group(1), m.group(4)) not in seen:
                seen.add((m.group(1), m.group(4)))
                print("%s:%s: %s" % (os.path.basename(m.group(1)), m.group(2), m.group(4)[:200]))
            elif "Undefined symbols" in l or l.strip().startswith('"_') or "ld: " in l:
                print(l.rstrip()[:200])
atexit.register(lambda: errors() if sys.exc_info()[0] or not os.path.exists(os.path.join(work, ".ok")) else None)
jobs = os.cpu_count() or 2
if game == "platinum":
    sys.path.insert(0, os.path.join(builders, "hgss"))
    sys.path.insert(0, os.path.join(builders, "plat"))
    import plat_build_mac as b
    tree = b.source(work, None, None)
    b.gen(tree)
    groups, ai = b.compile_game(work, tree, kit, jobs)
    made = b.link(work, tree, groups, ai, kit)
    exe = os.path.join(made, b.NAME)
else:
    sys.path.insert(0, os.path.join(builders, "hgss"))
    import hgss_build_mac as b
    K = os.path.join(kit, "hgss-" + game)
    tree, pin = b.source(work, None)
    b.gen(work, tree, pin)
    objs = b.compile_game(work, tree, pin, K, game, jobs)
    made = b.link(work, objs, K, game)
    exe = os.path.join(made, "fulldex-native-" + game)
print(subprocess.run(["file", exe], stdout=subprocess.PIPE, universal_newlines=True).stdout.strip())
print(subprocess.run(["otool", "-L", exe], stdout=subprocess.PIPE, universal_newlines=True).stdout.strip())
print("linked: %s (%d bytes)" % (exe, os.path.getsize(exe)))
os.remove(exe)
open(os.path.join(work, ".ok"), "w").close()

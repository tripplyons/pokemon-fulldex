#!/usr/bin/env python3
"""A check, on GitHub's Macs, that Put On My iPhone's builders of the native Platinum and HeartGold / SoulSilver
compile and link the game for iPhones with the iPhone kit as the player's PC does: no Apple SDK in the build (LLVM's
clang and ld64.lld, FullDex's iOS declarations, LLVM's libc++ headers), the game's public source downloaded at its
pin, no ROM (none is ever on GitHub). The iOS SDK is used only to sort what the game takes from iOS into the link
stubs (ios_tbd.py: names only). The game made is only checked, never kept or uploaded.

    ios_decomp_check.py platinum|heartgold|soulsilver BUILDERS KIT IOS_KIT LLVM_BIN LIBCXX_V1 WORK

LLVM_BIN: clang, ld.lld, llvm-nm, llvm-ar and llvm-strip. LIBCXX_V1: LLVM's libc++ headers. Leaves WORK/tbd (the stubs).
"""
import atexit, glob, os, re, shutil, subprocess, sys

game, builders, kit, ios_kit0, llvm, v1, work = [os.path.abspath(x) if i else x for i, x in enumerate(sys.argv[1:8])]
os.makedirs(work, exist_ok=True)
HERE = os.path.dirname(os.path.abspath(__file__))

def errors():
    # (on failure: each error's place and message, once, never the code lines the compiler quotes under it)
    seen = set()
    for lg in glob.glob(os.path.join(work, "*_ios*.log")):
        for l in open(lg, errors="replace"):
            m = re.match(r"^(\S+?):(\d+):\d+: (error|fatal error): (.*)$", l.strip())
            if m and (m.group(1), m.group(4)) not in seen:
                seen.add((m.group(1), m.group(4)))
                print("%s:%s: %s" % (os.path.basename(m.group(1)), m.group(2), m.group(4)[:200]))
            elif "undefined symbol" in l or l.strip().startswith(">>> referenced") or "ld64.lld: error" in l:
                print(l.rstrip()[:200])
atexit.register(lambda: errors() if not os.path.exists(os.path.join(work, ".ok")) else None)

# the iPhone headers as the PC has them: ios-kit with LLVM's libc++ headers beside it
ios_kit = os.path.join(work, "ios-kit")
shutil.rmtree(ios_kit, ignore_errors=True)
shutil.copytree(ios_kit0, ios_kit)
if not os.path.isdir(os.path.join(ios_kit, "v1")):
    shutil.copytree(v1, os.path.join(ios_kit, "v1"), ignore=shutil.ignore_patterns("__config_site"))
clang, lld, nm = os.path.join(llvm, "clang"), os.path.join(llvm, "ld.lld"), os.path.join(llvm, "llvm-nm")
if not os.path.exists(lld):
    lld = shutil.which("ld.lld")   # (Homebrew's lld is a package of its own)
jobs = os.cpu_count() or 2
sdk = subprocess.check_output(["xcrun", "--sdk", "iphoneos", "--show-sdk-path"], universal_newlines=True).strip()
tbd = os.path.join(work, "tbd")

def stubs(objs, K):
    libs = [os.path.join(K, "lib", n) for n in open(os.path.join(K, "lib", "order.txt")).read().split() if not n.startswith("GAME:")]
    files = objs + libs + [os.path.join(K, "lib", "libenet.a")] + glob.glob(os.path.join(K, "obj", "*.o"))
    r = subprocess.run([sys.executable, os.path.join(HERE, "ios_tbd.py"), tbd, sdk, nm] + files)
    for f in ("libSystem.tbd", "libc++.tbd"):
        shutil.copyfile(os.path.join(tbd, f), os.path.join(ios_kit, f))
    if r.returncode:
        sys.exit("the link stubs could not be made")

if game == "platinum":
    sys.path.insert(0, os.path.join(builders, "hgss"))
    sys.path.insert(0, os.path.join(builders, "plat"))
    import plat_build_ios as b
    tree = b.source(work, None, None)
    b.gen(tree)
    groups, ai = b.compile_game(work, tree, kit, ios_kit, clang, jobs)
    stubs([o for v in groups.values() for o in v] + [ai], kit)
    made = b.link(work, tree, groups, ai, kit, ios_kit, clang, lld, os.path.join(tbd, "loader.tbd"))
    exe = os.path.join(made, b.NAME)
else:
    sys.path.insert(0, os.path.join(builders, "hgss"))
    import hgss_build_ios as b
    K = os.path.join(kit, "hgss-" + game)
    tree, pin = b.source(work, None)
    b.gen(work, tree, pin)
    objs = b.compile_game(work, tree, pin, K, ios_kit, clang, game, jobs)
    stubs(list(objs), K)
    made = b.link(work, objs, K, ios_kit, clang, lld, os.path.join(tbd, "loader.tbd"), game)
    exe = os.path.join(made, "fulldex-native-" + game)
print(subprocess.run(["file", exe], stdout=subprocess.PIPE, universal_newlines=True).stdout.strip())
print(subprocess.run(["otool", "-L", exe], stdout=subprocess.PIPE, universal_newlines=True).stdout.strip())
und = subprocess.run([nm, "-u", exe], stdout=subprocess.PIPE, universal_newlines=True).stdout.split()
print("bound at load: %d names (%d of FullDex's SDL2)" % (len(und), len([u for u in und if u.startswith("_SDL_")])))
ep = subprocess.run([nm, "-g", "--defined-only", exe], stdout=subprocess.PIPE, universal_newlines=True).stdout
if " _ntr_main" not in ep:
    sys.exit("no ntr_main in the bundle")
print("linked: %s (%d bytes)" % (exe, os.path.getsize(exe)))
os.remove(exe)
open(os.path.join(work, ".ok"), "w").close()

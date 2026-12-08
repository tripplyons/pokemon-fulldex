#!/usr/bin/env python3
"""The link stubs of Put On My iPhone's native DS games (ios-kit's libSystem.tbd and libc++.tbd), made on GitHub's
Macs: what the game's objects and the iPhone kit's archives take from outside themselves, sorted by which of iOS's
libraries has it (the iOS SDK's own stubs say), names only. The player's PC links the game against these with no
Apple SDK; FullDex for iPhone's program answers the rest (SDL2: loader.tbd, a stand-in for GitHub's check only).

    ios_tbd.py OUT_DIR SDK_DIR NM FILE... [--keep OLD.tbd ...]

FILE: objects and archives. --keep: stubs whose names stay in (the games already made with them). Writes
OUT_DIR/libSystem.tbd, libc++.tbd, loader.tbd and needs.txt; names in none of them are listed, and the link decides.
"""
import os, re, subprocess, sys

args = sys.argv[1:]
keep = []
if "--keep" in args:
    i = args.index("--keep"); keep = args[i + 1:]; args = args[:i]
out, sdk, nm, files = args[0], args[1], args[2], args[3:]
os.makedirs(out, exist_ok=True)

und, dfn = set(), set()
for k in range(0, len(files), 200):
    r = subprocess.run([nm, "-g"] + files[k:k + 200], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, universal_newlines=True)
    for l in r.stdout.split("\n"):
        f = l.split()
        if len(f) == 2 and f[0] == "U": und.add(f[1])
        elif len(f) == 3 and f[1] in "TDBSCVWIRtdbsr": dfn.add(f[2])

def tbd_names(path):
    """every exported name in an SDK stub (all its documents: what it re-exports too)"""
    t = open(path, errors="replace").read()
    names = set()
    for m in re.finditer(r"(?:symbols|weak-symbols|thread-local-symbols|objc-classes|objc-eh-types|objc-ivars):\s*\[([^\]]*)\]", t):
        for n in m.group(1).replace("\n", " ").split(","):
            n = n.strip().strip("'\"")
            if n: names.add(n)
    return names

lib = os.path.join(sdk, "usr", "lib")
sysn = tbd_names(os.path.join(lib, "libSystem.B.tbd"))
cxxn = set()
for f in ("libc++.1.tbd", "libc++abi.tbd"):
    if os.path.exists(os.path.join(lib, f)):
        cxxn |= tbd_names(os.path.join(lib, f))
for k in keep:
    t = open(k).read()
    for m in re.finditer(r"'([^']+)'|\b(_[\w$.]+|dyld_stub_binder)\b", t):
        n = m.group(1) or m.group(2)
        if n and (n.startswith("_") or n == "dyld_stub_binder"):
            und.add(n)

need = sorted(und - dfn)
s, c, ld, miss = [], [], [], []
for n in need:
    if n in sysn: s.append(n)
    elif n in cxxn: c.append(n)
    elif n.startswith("_SDL_"): ld.append(n)
    else: miss.append(n)
if "dyld_stub_binder" not in s: s.append("dyld_stub_binder")

def write(name, install, ver, names):
    q = ", ".join("'%s'" % n for n in sorted(names))
    open(os.path.join(out, name), "w").write(
        "--- !tapi-tbd\ntbd-version:     4\ntargets:         [ arm64-ios ]\ninstall-name:    '%s'\ncurrent-version: %s\n"
        "exports:\n  - targets:     [ arm64-ios ]\n    symbols:     [ %s ]\n...\n" % (install, ver, q))
write("libSystem.tbd", "/usr/lib/libSystem.B.dylib", "1351", s)
write("libc++.tbd", "/usr/lib/libc++.1.dylib", "1300", c)
write("loader.tbd", "@executable_path/FullDex", "1", ld)   # (GitHub's check only: FullDex's program has these)
open(os.path.join(out, "needs.txt"), "w").write("\n".join(need) + "\n")
print("libSystem %d, libc++ %d, FullDex's SDL2 %d, none %d" % (len(s), len(c), len(ld), len(miss)))
if miss:
    # (names the archives' unused parts take, which the link's -dead_strip drops with them; the link says if one is used)
    print("in none of iOS's libraries (left to the link): " + " ".join(miss[:80]))

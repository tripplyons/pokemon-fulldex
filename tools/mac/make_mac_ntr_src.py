#!/usr/bin/env python3
"""The sources of libntr and its libraries (libntrsystem, libntrwifi, libntrdwc, libvct, yyjson) as FullDex's Linux
build of a decompiled game has them (the local copies with FullDex's changes), with how each file is compiled and
which archive it goes in, for building the same archives for macOS on GitHub's Macs (mac_ntr_kit.py). No game code:
only the subprojects/ folders, the generated libntr headers and FullDex's own glue file (fd_ppw_linux.c).

    make_mac_ntr_src.py BUILD_DIR OUT_DIR NAME

BUILD_DIR: the game's Linux meson build (build_lnx, with build.ninja and compile_commands.json).
"""
import json, os, re, shlex, shutil, subprocess, sys

b, outdir, name = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]), sys.argv[3]
src = os.path.dirname(b)
out = os.path.join(outdir, name)
shutil.rmtree(out, ignore_errors=True)
os.makedirs(out)

L = open(os.path.join(b, "build.ninja")).read().split("\n")
i = next(k for k, l in enumerate(L) if l.startswith("build main: "))
var = {}
for l in L[i + 1:]:
    if not l.startswith(" "):
        break
    k, v = l.strip().split(" = ", 1)
    var[k] = v
cc = {os.path.normpath(os.path.join(x["directory"], shlex.split(x["command"])[shlex.split(x["command"]).index("-o") + 1])): x
      for x in json.load(open(os.path.join(b, "compile_commands.json")))}

def rel(p):
    p = os.path.normpath(os.path.join(b, p))
    if p.startswith(src + "/"):
        return p[len(src) + 1:]
    return None

def flags(cmd):
    """the compile's flags, paths made @S (the source tree) and @B (the build tree), compiler and outputs left out; a
    precompiled header becomes the header it was made from (-include)"""
    a = shlex.split(cmd)[1:]
    keep, skip = [], False
    for n, x in enumerate(a):
        if skip:
            skip = False
            continue
        if x == "-include-pch":
            skip = True
            pch = os.path.normpath(os.path.join(b, a[n + 1]))
            h = cc.get(pch)
            if h is None:
                sys.exit("no compile command for the precompiled header %s" % pch)
            f = os.path.normpath(os.path.join(h["directory"], h["file"]))
            keep += ["-include", "@S/" + f[len(src) + 1:]]
            continue
        if x in ("-o", "-MF", "-MQ", "-target", "-c"):
            skip = True
            continue
        if x in ("-MD", "-fdiagnostics-color=always") or x.startswith("-Wl,"):
            continue
        if x.startswith("-I"):
            p = x[2:]
            p = os.path.normpath(os.path.join(b, p))
            if p.startswith(b + "/") or p == b:
                x = "-I@B" + p[len(b):]
            elif p.startswith(src + "/"):
                x = "-I@S/" + p[len(src) + 1:]
            elif "/SDL2" in p and p.endswith("SDL2"):
                x = "-I@SDL2"
            elif "lnx-deps/include" in p:
                x = "-I@DEPS"
            else:
                continue
        keep.append(x)
    return keep

archives, order, units = {}, [], []
for a in shlex.split(var["LINK_ARGS"]):
    if not a.endswith(".a"):
        continue
    if a.startswith("lib/"):
        order.append("GAME:" + os.path.basename(a)[:-2])
        continue
    ap = os.path.join(b, a)
    members = subprocess.check_output(["ar", "t", ap], text=True).split()
    order.append(os.path.basename(a))
    for m in members:
        obj = os.path.normpath(os.path.join(os.path.dirname(ap), m))
        x = cc.get(obj)
        if x is None:
            sys.exit("no compile command for %s (%s)" % (obj, a))
        f = os.path.normpath(os.path.join(x["directory"], x["file"]))
        if not f.startswith(src + "/subprojects/"):
            sys.exit("not a subproject's file: %s" % f)
        cmd0 = shlex.split(x["command"])
        lang = "c++" if " c++ " in " " + " ".join(cmd0[:3]) + " " or f.endswith((".cpp", ".cc")) else "c"
        units.append({"src": f[len(src) + 1:], "archive": os.path.basename(a), "lang": lang, "flags": flags(x["command"]),
                      "obj": obj[len(b) + 1:]})
# the program's own start (crt0) and FullDex's glue, linked as objects
ins = re.split(r" \|\|? ", L[i][len("build main: "):].split(" ", 1)[1])[0].split()
crt = [x for x in ins if x.startswith("subprojects/")]
extra = []
for o in crt:   # (FullDex's glue file, fdlinux/fd_ppw_linux.c, takes the game's headers: the player's Mac compiles it)
    x = cc[os.path.normpath(os.path.join(b, o))]
    f = os.path.normpath(os.path.join(x["directory"], x["file"]))
    extra.append({"src": f[len(src) + 1:], "lang": "c", "flags": flags(x["command"]), "obj": os.path.basename(o)})
# the files: every subproject these compile from, the generated libntr headers, the glue file
for d in sorted({u["src"].split("/")[1] for u in units + extra if u["src"].startswith("subprojects/")}):
    shutil.copytree(os.path.join(src, "subprojects", d), os.path.join(out, "S", "subprojects", d), symlinks=False,
                    ignore=shutil.ignore_patterns(".git", "build*", "*.o", "*.a"))
for u in extra:
    if not u["src"].startswith("subprojects/"):
        os.makedirs(os.path.dirname(os.path.join(out, "S", u["src"])), exist_ok=True)
        shutil.copyfile(os.path.join(src, u["src"]), os.path.join(out, "S", u["src"]))
for root, dirs, files in os.walk(os.path.join(b, "subprojects")):
    for fn in files:
        if fn.endswith((".h", ".hpp", ".inc")):
            p = os.path.join(root, fn)
            d = os.path.join(out, "B", os.path.relpath(p, b))
            os.makedirs(os.path.dirname(d), exist_ok=True)
            shutil.copyfile(p, d)
# a Mac: OpenGL 4.1 at most, and only as a forward-compatible core profile; the shaders' language 4.10 (they use
# nothing of 4.20), the debug messages only where the driver has them
sim = os.path.join(out, "S", "subprojects", "libntr", "libraries", "sim", "src")
for fn in os.listdir(os.path.join(sim, "shaders")):
    p = os.path.join(sim, "shaders", fn)
    t = open(p).read()
    open(p, "w").write(t.replace("#version 420 core", "#version 410 core"))
p = os.path.join(sim, "sim_main.cpp")
t = open(p).read()
a = "  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);\n"
if t.count(a) != 1: sys.exit("sim_main.cpp: no OpenGL minor version")
t = t.replace(a, "#ifdef __APPLE__\n  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);\n  SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);\n#else\n" + a + "#endif\n")
a = "  glEnable(GL_DEBUG_OUTPUT);\n  glDebugMessageCallback(MessageCallback, 0);\n"
if t.count(a) != 1: sys.exit("sim_main.cpp: no debug messages")
t = t.replace(a, "  if (glDebugMessageCallback) {\n    glEnable(GL_DEBUG_OUTPUT);\n    glDebugMessageCallback(MessageCallback, 0);\n  }\n")
open(p, "w").write(t)
# a Mac: libntrdwc's own wctype_t is not the system's; libntrwifi's sockets made non-blocking as Linux's SOCK_NONBLOCK does
p = os.path.join(out, "S", "subprojects", "libntrdwc", "include", "decomp", "decomp_defs.h")
if os.path.exists(p):
    t = open(p).read()
    if "typedef ushort wctype_t;" in t and "dwc_wctype_t" not in t:
        t = t.replace("typedef ushort wctype_t;", "#ifdef __APPLE__\n#define wctype_t dwc_wctype_t\n#endif\ntypedef ushort wctype_t;")
        open(p, "w").write(t)
p = os.path.join(out, "S", "subprojects", "libntrwifi", "libraries", "cps", "src", "network.c")
if os.path.exists(p):
    t = open(p).read()
    if "SOCK_NONBLOCK" in t and "fd_socket_nb" not in t:
        t = ("#if defined(__APPLE__)\n#include <sys/socket.h>\n#include <fcntl.h>\n"
             "static int fd_socket_nb(int d, int t, int p) { int s = socket(d, t, p); if (s >= 0) fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK); return s; }\n"
             "#define SOCK_NONBLOCK 0x40000000\n#define socket(d, t, p) ((t) & SOCK_NONBLOCK ? fd_socket_nb(d, (t) & ~SOCK_NONBLOCK, p) : socket(d, t, p))\n#endif\n") + t
        open(p, "w").write(t)
json.dump({"order": order, "units": units, "extra": extra}, open(os.path.join(out, "ntr.json"), "w"), indent=0)
print("%s: %d files in %d archives, %d objects of its own" % (name, len(units), len([o for o in order if not o.startswith("GAME:")]), len(extra)))

#!/usr/bin/env python3
"""build_desktop_ntr_kit.py -- FullDex's own libntr kit for a desktop computer (macOS or Linux, arm64 or x86_64): the
kit the Android build makes (build_android_ntr_kit.py: libsim from the public libntr sources with all of FullDex's
patches, and libfdview.a, FullDex's single-screen view from ntr_view.cpp), built for SDL2 and desktop OpenGL (core
profile: 4.1 on a Mac, 4.2 elsewhere) and linked into a program, not a shared library.

    python3 tools/native/desktop/build_desktop_ntr_kit.py --out DIR [--work DIR] [--os macos|linux]
        [--arch arm64|x86_64] [--games heartgold,soulsilver,platinum] [--reuse-subprojects DIR] [--firmware FILE]
        [--sdl2-tgz FILE] [--enet-tgz FILE] [--jobs N]

--os and --arch default to this computer's. The kit is OUT/<kit name>/ for each game, as the Android kit lays it out
(lib/ with order.txt, inc/, obj/ntr_crt0.o), with SDL2 built static (lib/libSDL2.a) from --sdl2-tgz (else downloaded).

The patches are build_android_ntr_kit.py's own functions, called in the order its main() calls them (read from its
source, so a patch added there reaches this kit too); only its Android meson target is left out. What this kit adds
on top (each marked FULLDEX_DSK_ in the patched source):
  - the meson target 'desktop' (patch_meson_desktop) with the flags of the target: SDK_BUILD_LINUX and, on a Mac,
    SDK_BUILD_MACOS; FULLDEX_DESKTOP; -fno-common, so the DS registers are defined in sim_vars.c in their order;
  - FullDex's own input on the desktop (the merged game controllers, the touch through FullDex's view, the
    single-screen layout by default), which the Android patches keep to SDK_BUILD_ANDROID / SDK_BUILD_IOS;
  - OpenGL 4.1 core on a Mac (FULLDEX_DSK_GL41): shaders 4.10, a forward-compatible context, ImGui's GLSL 4.10;
  - test hooks (fd_desktop.cpp, FULLDEX_DSK_TEST), the same as upstream's Mac libsim's, for run_headless.py:
      FULLDEX_HIDDEN=1    the window is made hidden (nothing on screen; OpenGL still draws)
      FULLDEX_KEYS        "A-B:NAME" holds a DS key from frame A to B (A B X Y L R START SELECT UP DOWN LEFT RIGHT),
                          "A-B:Tx.y" touches the touch screen at DS pixel (x, y); items separated by commas
      FULLDEX_SHOT        frames whose composed window is written as shot-NNNNN.ppm ("60,300" or "100-900/50")
      fdquit.txt          in the current folder: the program ends (exit 0) at the next frame
      FULLDEX_SDL_KEYS    "A-B:NAME" real SDL keyboard events (SDL_PushEvent) with SDL's key name ("X", "Return",
                          "Left Shift", "Up"): the program's own keyboard mapping is tested
      FULLDEX_SDL_PAD     "A-B:NAME" a virtual game controller (SDL_JoystickAttachVirtualEx) with SDL's button names
                          (a b x y back start leftshoulder rightshoulder dpup dpdown dpleft dpright rightstick) and
                          "righttrigger": the program's own controller mapping is tested
      FULLDEX_WINDOW      "WxH": the window's size (default 1280x720 in the single-screen layout)
      FULLDEX_LAYOUT      single, vertical, horizontal or large, before sim_config.ini's

Needs: python3, meson, ninja, cmake, clang (a Mac: Apple's Command Line Tools), git (when the subprojects are cloned).
"""
import argparse
import concurrent.futures
import glob
import hashlib
import inspect
import os
import platform
import re
import shutil
import subprocess
import sys
import tarfile
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
ANDROID_DIR = os.path.join(REPO, "tools", "android", "native")
MAC_TOOLS = os.path.join(REPO, "tools", "mac")
sys.path.insert(0, ANDROID_DIR)
import build_android_ntr_kit as bak  # noqa: E402  (the patch functions, not copied)

SDL2_URL = "https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-2.32.10.tar.gz"
BUILDER_NAME = "FullDex-Native-Builder-1.9.1-mac"
BUILDER_URL = "https://github.com/mamesj/fulldex/releases/download/fulldex-native-builder-1.9.1/" + BUILDER_NAME + ".tar.xz"
BUILDER_SHA256 = "f33f90b1cc69bfd62285a6401a4b3675f19b08f9be0de52674b6b62f219c9cbb"
GAME_SPECS = bak.GAME_SPECS
patch_once, rd, wr, run = bak.patch_once, bak.rd, bak.wr, bak.run


def host_os():
    return {"Darwin": "macos", "Linux": "linux"}.get(platform.system(), platform.system().lower())


def host_arch():
    m = platform.machine().lower()
    return "arm64" if m in ("arm64", "aarch64") else "x86_64" if m in ("x86_64", "amd64") else m


class Target:
    """The desktop computer the kit is for: its system, processor and compilers. macOS-only parts read .mac."""

    def __init__(self, os_name, arch, cc=None, cxx=None):
        self.os, self.arch = os_name, arch
        self.mac = os_name == "macos"
        self.cc = cc or os.environ.get("CC") or "clang"
        self.cxx = cxx or os.environ.get("CXX") or "clang++"
        if self.mac:
            self.min = "11.0"
            self.tflags = ["-arch", arch, "-mmacosx-version-min=" + self.min]
        else:
            self.min = None
            self.tflags = ["-fPIC"]
        self.ar = "ar"
        self.arch_defs = (["-DSDK_AARCH64"] if arch == "arm64" else ["-DSDK_X86", "-DSDK_CODE_X86"])
        self.sys_defs = ["-DSDK_BUILD_LINUX"] + (["-DSDK_BUILD_MACOS"] if self.mac else [])

    def defs(self):
        """the defines every libntr unit and the game get (the kit's headers depend on them)"""
        return ["-DSDK_PORT"] + self.arch_defs + self.sys_defs + ["-DSDK_64BIT", "-D_NITRO", "-DFULLDEX_DESKTOP"]


# ---------------------------------------------------------------------------------------------------------------------
# The Android kit's patches, in the order its main() applies them

def android_patch_order():
    """build_android_ntr_kit.main()'s patch calls, as (function, argument name, after the GLES/iOS scripts), in order.
    patch_meson_android is left out: patch_meson_desktop takes its place."""
    src = inspect.getsource(bak.main)
    calls, after = [], False
    for line in src.split("\n"):
        if 'for script in ("ntr_gles.py", "ntr_ios.py")' in line:
            after = True
        m = re.match(r"\s+(patch_\w+)\((libntr_dir|sub_root)\)\s*$", line)
        if m and m.group(1) != "patch_meson_android":
            calls.append((getattr(bak, m.group(1)), m.group(2), after))
    if not after or len(calls) < 10:
        sys.exit("build_android_ntr_kit.main() is not laid out as expected (%d patch calls)" % len(calls))
    return calls


# ---------------------------------------------------------------------------------------------------------------------
# The meson target 'desktop'

def patch_meson_desktop(src_root, t):
    """build_target 'desktop' in the five subprojects (as patch_meson_android adds 'android'), and fd_view.h beside
    libsim's sources. Libsim's SDL2 and enet are the kit's own (headers from the cross file's include path)."""
    for sub in ("libntr", "libntrsystem", "libntrwifi", "libntrdwc", "libvct"):
        mo = os.path.join(src_root, sub, "meson.options")
        if os.path.exists(mo):
            s = rd(mo)
            if "'desktop'" not in s:
                if "'android']" in s:
                    s = s.replace("'android']", "'android', 'desktop']")
                elif "'prospero']" in s:
                    s = s.replace("'prospero']", "'prospero', 'desktop']")
                elif "'linux']" in s:
                    s = s.replace("'linux']", "'linux', 'desktop']")
                wr(mo, s)
    defs = t.defs()
    mb = os.path.join(src_root, "libntr", "meson.build")
    s = rd(mb)
    if "'c', 'cpp', 'nasm'" in s:
        wr(mb, s.replace("'c', 'cpp', 'nasm'", "'c', 'cpp'", 1))
    args = ",\n".join("        '%s'" % d for d in defs + ["-fno-common", "-w"])
    patch_once(mb, "if (build_target == 'linux')\n",
               "if (build_target == 'desktop') # FULLDEX_DSK_MESON\n    nitrosdk_args += [\n%s,\n    ]\nendif\n\n"
               "if (build_target == 'linux')\n" % args, "FULLDEX_DSK_MESON")
    for what in ("tools", "components"):
        patch_once(mb, "subdir('%s')\n" % what,
                   "if (build_target != 'desktop') # FULLDEX_DSK_MESON_%s\nsubdir('%s')\nendif\n" % (what, what),
                   "FULLDEX_DSK_MESON_%s" % what)
    sim_src = os.path.join(src_root, "libntr", "libraries", "sim", "src")
    shutil.copyfile(os.path.join(ANDROID_DIR, "fd_view.h"), os.path.join(sim_src, "fd_view.h"))
    shutil.copyfile(os.path.join(HERE, "fd_desktop.cpp"), os.path.join(sim_src, "fd_desktop.cpp"))
    smb = os.path.join(sim_src, "meson.build")
    # glad (desktop OpenGL's loader) and the file dialog, as the Linux target; FullDex's test hooks
    patch_once(smb, "if(build_target == 'linux' or build_target == 'win64')",
               "if(build_target == 'linux' or build_target == 'win64' or build_target == 'desktop')",
               "or build_target == 'desktop')")
    patch_once(smb, "libsim_srcs = files(\n",
               "libsim_srcs = files( # FULLDEX_DSK_TEST\n    'fd_desktop.cpp',\n", "FULLDEX_DSK_TEST")
    # (fd_desktop.cpp only for the desktop target: elsewhere it compiles to nothing, its body is #ifdef FULLDEX_DESKTOP)
    lsm = os.path.join(src_root, "libntr", "libraries", "sim", "meson.build")
    patch_once(lsm, "sdl2_lib = library('SDL2')\nenet_lib = library('enet')\n",
               "if(build_target == 'desktop') # FULLDEX_DSK_MESON_DEPS\nsdl2_dep = declare_dependency()\n"
               "enet_dep = declare_dependency()\nelse\nsdl2_lib = library('SDL2')\nenet_lib = library('enet')\nendif\n",
               "FULLDEX_DSK_MESON_DEPS")
    patch_once(lsm, "sdl2_dep = declare_dependency(dependencies: [sdl2_lib])",
               "if(build_target != 'desktop')\nsdl2_dep = declare_dependency(dependencies: [sdl2_lib])\nendif",
               "if(build_target != 'desktop')\nsdl2_dep")
    for sub in ("libntrsystem", "libntrwifi", "libntrdwc", "libvct"):
        p = os.path.join(src_root, sub, "meson.build")
        s = rd(p)
        if "build_target == 'desktop'" not in s:
            s = s.replace("if (build_target == 'linux')",
                          "if (build_target == 'desktop')\n    add_project_arguments(%r, language: ['c', 'cpp'])\nendif\n"
                          "if (build_target == 'linux')" % (defs + ["-w"]), 1)
            wr(p, s)
    # the rest of patch_meson_android that is not about the target: sim_config's DNS fields, git info, wctype_t
    sc = os.path.join(src_root, "libntr", "include", "simulator", "config", "sim_config.h")
    if os.path.exists(sc):
        s = rd(sc)
        if "primaryDns" not in s:
            wr(sc, s.replace("} SIM_config_type;", "    char primaryDns[32];\n    char secondaryDns[32];\n} SIM_config_type;", 1))
    gi = os.path.join(src_root, "libntr", "gen", "nitro", "git_info", "gen_git_info.py")
    if os.path.exists(gi):
        s = rd(gi)
        if "except Exception:" not in s:
            wr(gi, s.replace(
                "    return subprocess.check_output(['git', 'rev-parse', '--short', 'HEAD']).decode('ascii').strip()",
                "    try:\n        return subprocess.check_output(['git', 'rev-parse', '--short', 'HEAD']).decode('ascii').strip()\n"
                "    except Exception:\n        return 'fulldex'", 1))
    dp = os.path.join(src_root, "libntrdwc", "include", "decomp", "decomp_defs.h")
    if os.path.exists(dp):
        s = rd(dp)
        if "dwc_wctype_t" not in s:
            wr(dp, s.replace("typedef ushort wctype_t;",
                             "#if defined(__APPLE__) || defined(__ANDROID__)\n#if __has_include(<wctype.h>)\n#include <wctype.h>\n"
                             "#endif\n#define wctype_t dwc_wctype_t\n#endif\ntypedef ushort wctype_t;", 1))
    # libntrwifi's sockets: SOCK_NONBLOCK is Linux's (make_mac_ntr_src.py's change, for a Mac)
    p = os.path.join(src_root, "libntrwifi", "libraries", "cps", "src", "network.c")
    if t.mac and os.path.exists(p):
        s = rd(p)
        if "SOCK_NONBLOCK" in s and "fd_socket_nb" not in s:
            wr(p, "#if defined(__APPLE__) /* FULLDEX_DSK_SOCK */\n#include <sys/socket.h>\n#include <fcntl.h>\n"
                  "static int fd_socket_nb(int d, int t, int p) { int s = socket(d, t, p); if (s >= 0) fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK); return s; }\n"
                  "#define SOCK_NONBLOCK 0x40000000\n#define socket(d, t, p) ((t) & SOCK_NONBLOCK ? fd_socket_nb(d, (t) & ~SOCK_NONBLOCK, p) : socket(d, t, p))\n#endif\n" + s)


# ---------------------------------------------------------------------------------------------------------------------
# What the desktop needs in libsim's sources beyond the Android patches

ANDROID_GUARD = "defined(SDK_BUILD_ANDROID) || defined(SDK_BUILD_IOS)"
DESKTOP_GUARD = "defined(SDK_BUILD_ANDROID) || defined(SDK_BUILD_IOS) || defined(FULLDEX_DESKTOP) /* FULLDEX_DSK */"
NOT_ANDROID_GUARD = "!defined(SDK_BUILD_ANDROID) && !defined(SDK_BUILD_IOS)"
NOT_DESKTOP_GUARD = "!defined(SDK_BUILD_ANDROID) && !defined(SDK_BUILD_IOS) && !defined(FULLDEX_DESKTOP) /* FULLDEX_DSK */"


def widen_guard(path, keep=()):
    """Every '#if defined(SDK_BUILD_ANDROID) || defined(SDK_BUILD_IOS)' in PATH holds on the desktop too, but for
    the lines KEEP names (the text right after the guard's line)."""
    s = rd(path)
    out, n = [], 0
    lines = s.split("\n")
    for i, line in enumerate(lines):
        nxt = lines[i + 1] if i + 1 < len(lines) else ""
        if line.strip().startswith("#if") and line.rstrip().endswith(ANDROID_GUARD) and not any(k in nxt for k in keep):
            line = line.replace(ANDROID_GUARD, DESKTOP_GUARD); n += 1
        elif line.strip().startswith("#if") and line.rstrip().endswith(NOT_ANDROID_GUARD) and not any(k in nxt for k in keep):
            line = line.replace(NOT_ANDROID_GUARD, NOT_DESKTOP_GUARD); n += 1
        out.append(line)
    wr(path, "\n".join(out))
    return n


def patch_desktop_sources(libntr_dir, t):
    sim = os.path.join(libntr_dir, "libraries", "sim", "src")
    main_cpp = os.path.join(sim, "sim_main.cpp")
    input_cpp = os.path.join(sim, "sim_Input.cpp")
    gui_cpp = os.path.join(sim, "sim_gui.cpp")
    # FullDex's input (merged controllers, touch through the view) and its single-screen default on the desktop too.
    # (Not ntr_main, the full-screen window, or the window size in pixels: those stay Android's and iOS's.)
    keep = ("ntr_main", "SDL_WINDOW_FULLSCREEN", "SDL_GetWindowSizeInPixels", "SDL_WINDOW_ALLOW_HIGHDPI",
            "SDL_HINT_", "SDL_SetHint")
    n = 0
    for p in (main_cpp, input_cpp, gui_cpp):
        if "FULLDEX_DSK */" not in rd(p):
            n += widen_guard(p, keep)
    print("desktop: %d Android-only blocks widened to the desktop" % n, flush=True)
    # FULLDEX_DSK_G3_VBO: Android's 3D draws give their vertices from client memory on vertex array object 0
    # (patch_g3_client_verts, for Adreno). A core profile (a Mac's 4.1) has no client arrays and no object 0:
    # every glDrawArrays fails with GL_INVALID_OPERATION and the 3D layer stays black. The desktop keeps libsim's
    # own vertex array object and buffer.
    g3r = os.path.join(sim, "sim_g3_GlRenderer.cpp")
    s = rd(g3r)
    if "FULLDEX_DSK_G3_VBO" not in s and bak.G3_CLIENT_VERTS in s:
        s = s.replace(bak.G3_CLIENT_VERTS, "#if defined(FULLDEX_DESKTOP) /* FULLDEX_DSK_G3_VBO */\n" +
                      bak.G3_CLIENT_VERTS_OLD + "#else\n" + bak.G3_CLIENT_VERTS + "#endif\n", 1)
        off = "        for (GLuint fdAttr = 0; fdAttr < 3; fdAttr++) glDisableVertexAttribArray(fdAttr); /* FULLDEX_G3_CLIENT_VERTS_OFF */\n"
        if s.count(off) == 1:
            s = s.replace(off, "#if !defined(FULLDEX_DESKTOP) /* FULLDEX_DSK_G3_VBO */\n" + off + "#endif\n")
        wr(g3r, s)
    # libsim's own defaults (vertical, 10x) also apply to keys missing from an existing sim_config.ini; on the
    # desktop they are FullDex's single-screen view at 2x, as for a new file.
    cfg_c = os.path.join(sim, "config", "sim_config.c")
    s = rd(cfg_c)
    if "FULLDEX_DSK_DEFAULTS" not in s:
        old = "    aConfig->fullScreen = FALSE;\n"
        if s.count(old) != 1:
            sys.exit("desktop: no single fullScreen default in %s" % cfg_c)
        s = s.replace(old, "#if defined(FULLDEX_DESKTOP) /* FULLDEX_DSK_DEFAULTS */\n"
                      "    aConfig->internalResolutionScale = 2;\n"
                      "    aConfig->screenLayout = SIM_CONFIG_SCREEN_LAYOUT_SINGLE;\n#endif\n" + old)
        wr(cfg_c, s)
    if not t.mac:
        patch_linux_sources(libntr_dir)
    return n


# FULLDEX_DSK_COOKIE: libntr's fs (FULLDEX_ROM_FS) declares fopencookie with its own FdCookieIo, glibc's layout, for
# systems with no declaration of their own (Android, Apple's with fd_apple.c). glibc declares it with
# cookie_io_functions_t, so on Linux the call passes FdCookieIo as that struct.
DSK_COOKIE_OLD = "extern FILE *fopencookie(void *cookie, const char *mode, FdCookieIo io);\n"
DSK_COOKIE_NEW = ("#if defined(__GLIBC__) /* FULLDEX_DSK_COOKIE: glibc's own declaration, the same layout */\n"
                  "#define fopencookie(c, m, io) fopencookie((c), (m), *(cookie_io_functions_t *)&(io))\n#else\n"
                  + DSK_COOKIE_OLD + "#endif\n")


def patch_linux_sources(libntr_dir):
    """what Linux (glibc) needs in libntr's sources beyond the Android patches"""
    p = os.path.join(libntr_dir, "libraries", "fs", "src", "fs_file.c")
    if os.path.exists(p) and DSK_COOKIE_OLD in rd(p):
        patch_once(p, DSK_COOKIE_OLD, DSK_COOKIE_NEW, "FULLDEX_DSK_COOKIE")


DSK_MAIN_DECLS = r'''
#if defined(FULLDEX_DESKTOP) /* FULLDEX_DSK_TEST: fd_desktop.cpp */
extern "C" SDL_Window *FD_DskCreateWindow(const char *title, int x, int y, int w, int h, Uint32 flags);
extern "C" void FD_DskConfig(void);
extern "C" void FD_DskBeforeSwap(int drawn);
#define SDL_CreateWindow FD_DskCreateWindow
#if defined(__APPLE__) && !defined(TIMER_ABSTIME)
/* FULLDEX_DSK_SLEEP: macOS has no clock_nanosleep; the frame schedule's absolute wait as a relative nanosleep */
#define TIMER_ABSTIME 1
static inline int fd_dsk_clock_nanosleep(clockid_t clk, int flags, const struct timespec *t, struct timespec *rem) {
  struct timespec now, d;
  if (!(flags & TIMER_ABSTIME)) return nanosleep(t, rem) == 0 ? 0 : errno;
  clock_gettime(clk, &now);
  long long ns = ((long long)t->tv_sec - now.tv_sec) * 1000000000ll + (t->tv_nsec - now.tv_nsec);
  if (ns <= 0) return 0;
  d.tv_sec = (time_t)(ns / 1000000000ll); d.tv_nsec = (long)(ns % 1000000000ll);
  return nanosleep(&d, NULL) == 0 ? 0 : errno;
}
#define clock_nanosleep fd_dsk_clock_nanosleep
#endif
#endif
'''

DSK_POLL_DECLS = r'''
#if defined(FULLDEX_DESKTOP) && defined(__APPLE__) /* FULLDEX_DSK_POLL: fd_desktop.cpp, events off the main thread */
extern "C" int FD_DskPollEvent(SDL_Event *e);
#define SDL_PollEvent FD_DskPollEvent
#endif
'''


def patch_desktop_hooks(libntr_dir, t):
    """The calls into fd_desktop.cpp (FULLDEX_DSK_TEST), the mouse as the touch screen in FullDex's view
    (FULLDEX_DSK_TOUCH), and a Mac's OpenGL 4.1 (FULLDEX_DSK_GL41)."""
    sim = os.path.join(libntr_dir, "libraries", "sim", "src")
    main_cpp = os.path.join(sim, "sim_main.cpp")
    input_cpp = os.path.join(sim, "sim_Input.cpp")
    patch_once(main_cpp, "void SIM_SetInternalResolution(int internalRes) {\n",
               DSK_MAIN_DECLS + "\nvoid SIM_SetInternalResolution(int internalRes) {\n", "FULLDEX_DSK_TEST: fd_desktop")
    patch_once(main_cpp, "    if (!fdFfSkip && !fdLateRepeat) SDL_GL_SwapWindow(window);",
               "#if defined(FULLDEX_DESKTOP)\n    FD_DskBeforeSwap(!fdFfSkip && !fdLateRepeat); /* FULLDEX_DSK_TEST_SWAP */\n#endif\n"
               "    if (!fdFfSkip && !fdLateRepeat) SDL_GL_SwapWindow(window);", "FULLDEX_DSK_TEST_SWAP")
    patch_once(main_cpp, "  // Read the first 0x160 bytes of the rom and put it in the HW_ROM_HEADER_BUF\n",
               "#if defined(FULLDEX_DESKTOP)\n  FD_DskConfig(); /* FULLDEX_DSK_TEST_CONFIG */\n#endif\n\n"
               "  // Read the first 0x160 bytes of the rom and put it in the HW_ROM_HEADER_BUF\n", "FULLDEX_DSK_TEST_CONFIG")
    # sim_Input.cpp: fd_view.h on the desktop too; the scripted input after the player's; the mouse in the view
    patch_once(input_cpp, '#if defined(FD_TOUCHPAD)\n#include "fd_view.h"\n',
               '#if defined(FD_TOUCHPAD) || defined(FULLDEX_DESKTOP) /* FULLDEX_DSK_VIEW_H */\n#include "fd_view.h"\n',
               "FULLDEX_DSK_VIEW_H")
    patch_once(input_cpp, "namespace SIM::Input {\n",
               DSK_POLL_DECLS + '#if defined(FULLDEX_DESKTOP)\nextern "C" void FD_DskAfterInput(void);\n#endif\n'
               "namespace SIM::Input {\n", "FULLDEX_DSK_POLL")
    patch_once(input_cpp, """#endif
  } else if (touchPanelCoords[2] > touchPanelCoords[0] &&""",
               """#elif defined(FULLDEX_DESKTOP) /* FULLDEX_DSK_TOUCH: the mouse over FullDex's view, in window points */
    int dskW = 0, dskH = 0, dsX = 0, dsY = 0;
    SDL_GetWindowSize(SIM_GetSDLWindow(), &dskW, &dskH);
    if (s_tpData.touch && FD_Merged_MapTouch(x, y, dskW, dskH, &dsX, &dsY)) {
      s_tpData.x = (u16)dsX;
      s_tpData.y = (u16)dsY;
    } else {
      s_tpData.validity = 0;
      s_tpData.touch = 0;
    }
#endif
  } else if (touchPanelCoords[2] > touchPanelCoords[0] &&""", "FULLDEX_DSK_TOUCH")
    s = rd(input_cpp)
    end = """    s_tpData.validity = 0;
    s_tpData.touch = 0;
  }

}
"""
    if "FULLDEX_DSK_TEST_INPUT" not in s:
        if s.count(end) != 1:
            sys.exit("sim_Input.cpp: the end of Process() not found once (%d)" % s.count(end))
        wr(input_cpp, s.replace(end, end[:-2] + "#if defined(FULLDEX_DESKTOP)\n  FD_DskAfterInput(); /* FULLDEX_DSK_TEST_INPUT */\n#endif\n}\n"))
    pad_cpp = os.path.join(sim, "sim_gui_pad.cpp")
    s = rd(pad_cpp)
    if "FULLDEX_DSK_POLL" not in s:
        i = s.rfind("#include")
        i = s.index("\n", i) + 1
        wr(pad_cpp, s[:i] + DSK_POLL_DECLS + s[i:])
    if t.mac:
        # FULLDEX_DSK_GL41: a Mac has OpenGL 4.1 at most, as a forward-compatible core profile (make_mac_ntr_src.py)
        for fn in os.listdir(os.path.join(sim, "shaders")):
            p = os.path.join(sim, "shaders", fn)
            if not fn.endswith(".glsl"):
                continue
            s = rd(p)
            if "#version 420 core" in s:
                wr(p, s.replace("#version 420 core", "#version 410 core"))
        patch_once(main_cpp, "  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);\n",
                   "#if defined(__APPLE__) /* FULLDEX_DSK_GL41 */\n  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);\n"
                   "  SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);\n#else\n"
                   "  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);\n#endif\n", "FULLDEX_DSK_GL41")
        gui_cpp = os.path.join(sim, "sim_gui.cpp")
        patch_once(gui_cpp, '	const char * glsl_version = "#version 420";',
                   '	const char * glsl_version = "#version 410"; /* FULLDEX_DSK_GL41 */', "FULLDEX_DSK_GL41")
    # FULLDEX_DSK_GLDEBUG: the 3D engine marks each GX_Begin with glDebugMessageInsert (OpenGL 4.3); with 4.1 glad
    # leaves it NULL and the first 3D model (the title screen) jumps to address 0. Called only when loaded.
    dbg = "    glDebugMessageInsert(GL_DEBUG_SOURCE_APPLICATION,"
    for fn in ("g3_handler.cpp", "sim_g3_CommandHandler.cpp"):
        p = os.path.join(sim, fn)
        if os.path.exists(p) and dbg in rd(p):
            patch_once(p, dbg, "    if (glDebugMessageInsert) /* FULLDEX_DSK_GLDEBUG */\n" + dbg, "FULLDEX_DSK_GLDEBUG")


# ---------------------------------------------------------------------------------------------------------------------
# The DS registers laid out as on the DS (FULLDEX_DSK_HW_LAYOUT)
#
# The SDK and libsim reach many DS registers as "the first one plus n times the stride": the 16 sound channels from
# SOUND0CNT (sim7's snd_channel.c), the fog and toon tables from word 0 (G3X_SetFogTable copies 32 bytes), GX_Init's
# clears of the 2D engines' blocks, and the VRAM bank bytes. libsim's sim_vars.c declares only channel 0, and each
# table word with its _L and _H halves after it (8 bytes a word, not 4), so those writes land on adjacent variables.
# fd_hw_layout.s (assembled into libsim.a) defines every register of those blocks at its DS offset, read from libntr's
# nitro/hw/X86/ioreg_<MODULE>.h, and sim_vars.c's definitions of them are omitted. KEYINPUT starts at 0x03FF (no key
# held, as on the DS; at 0 a slow start reads START+SELECT+L+R and soft-resets). Both Android and desktop builds check
# the linked binary's layout with check_hw_layout().
G3X_TABLES = (
    ("EDGE_COLOR", 4, True),
    ("FOG_TABLE", 8, True),
    ("TOON_TABLE", 16, True),
    ("CLIPMTX_RESULT", 16, False),
    ("VECMTX_RESULT", 9, False),
)
IO_BLOCKS = (
    (("GX", "G2", "G3X"), 0x000, 0x070),
    (("MI",), 0x0B0, 0x0F0),
    (("OS",), 0x100, 0x110),
    (("GX",), 0x240, 0x250),
    (("SND",), 0x400, 0x1000),
    (("GXS", "G2S"), 0x1000, 0x1070),
)


def io_regs(libntr_dir, module):
    """{register name: (offset, size)} from libntr's nitro/hw/X86/ioreg_MODULE.h"""
    h = rd(os.path.join(libntr_dir, "include", "nitro", "hw", "X86", "ioreg_%s.h" % module))
    off, size = {}, {}
    for l in h.splitlines():
        f = l.split()
        if len(f) >= 3 and f[0] == "#define" and f[1].startswith("REG_") and f[1].endswith("_OFFSET"):
            try:
                off[f[1][4:-7]] = int(f[2], 16)
            except ValueError:
                pass
        elif len(f) >= 3 and f[0] == "#define" and f[1].startswith("reg_%s_" % module):
            for ty, n in (("REGType8v", 1), ("REGType16v", 2), ("REGType32v", 4), ("REGType64v", 8)):
                if ty in l:
                    size[f[1][len("reg_%s_" % module):]] = n
    return {"s_reg_%s_%s" % (module, n): (o, size.get(n, 4)) for n, o in off.items() if n in size}


def hw_layout_asm(libntr_dir, t):
    """fd_hw_layout.s for the target, and the names it defines"""
    u = "_" if t.mac else ""
    sec = ".section __DATA,__fd_hw" if t.mac else '.section .data.fd_hw,"aw"'
    out = ["// fd_hw_layout.s (build_desktop_ntr_kit.py, FULLDEX_DSK_HW_LAYOUT): DS registers at their DS offsets",
           "    " + sec, "    .p2align 4"]
    names = []

    def label(n):
        names.append(n)
        out.extend(["    .globl %s%s" % (u, n), "%s%s:" % (u, n)])
    label("s_reg_PAD_KEYINPUT")
    out += ["    .short 0x03FF", "    .p2align 4"]
    for name, words, halves in G3X_TABLES:
        for i in range(words):
            n = "s_reg_G3X_%s_%d" % (name, i)
            label(n)
            if halves:
                label(n + "_L")
            out.append("    .short 0")
            if halves:
                label(n + "_H")
            out.append("    .short 0")
        out.append("    .p2align 4")
    table_names = set(names)
    for modules, lo, hi in IO_BLOCKS:
        # The sound block runs to 0x1000, as on the DS (nothing is mapped there): libsim's sound code writes 16-bit
        # values past channel 15 (DS 0x520-0x743), which with the block ending at 0x520 landed on the sub engine's
        # DISPCNT and BG registers right after it and wiped the battle buttons' colors and labels.
        if modules == ("SND",):
            hi = max(hi, 0x1000)
        regs = sorted((o, n) for m in modules for n, (o, z) in io_regs(libntr_dir, m).items()
                      if lo <= o < hi and n not in table_names)
        at = lo
        for o, n in regs:
            if o > at:
                out.append("    .space 0x%x" % (o - at)); at = o
            label(n)
        out += ["    .space 0x%x" % (hi - at), "    .p2align 4"]
    # The sub screen's OBJ VRAM: the headers' HW_DB_OBJ_VRAM_END is the array's start + 0x40000 (the size the SDK
    # clears and loads), but sim_vars.c's array is 0x20000, so those writes run 128 KB into the data after it
    # (the title screen's 3D draw then calls a function pointer that was overwritten). It gets the whole 0x40000.
    out += ["    .p2align 12"]
    label("s_HW_DB_OBJ_VRAM")
    out += ["    .space 0x40000", "    .p2align 4"]
    # FULLDEX_DKP_DB_BG_VRAM: the sub screen's BG VRAM likewise. HW_DB_BG_VRAM_SIZE is HW_BG_VRAM's size (0x80000)
    # for a 0x20000-byte array; Platinum clears it by that size (evolution, egg hatch, credits). Give it 0x80000.
    out += ["    .p2align 12"]
    label("s_HW_DB_BG_VRAM")
    out += ["    .space 0x80000", "    .p2align 4"]
    return "\n".join(out) + "\n", names


def patch_hw_layout(libntr_dir, t):
    """sim_vars.c without the definitions fd_hw_layout.s makes"""
    p = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_vars.c")
    asm, names = hw_layout_asm(libntr_dir, t)
    want = set(names)
    s = rd(p)
    lines, gone = [], set()  # (lines already marked do not match again)
    for line in s.split("\n"):
        m = (re.match(r"\s*REGType\d+v\s+(\w+)\s*(=[^;]*)?;", line) or
             re.match(r"\s*u8\s+(s_HW_DB_OBJ_VRAM|s_HW_DB_BG_VRAM)\s*\[[^]]*\]\s*;", line))
        if m and m.group(1) in want:
            lines.append("/* FULLDEX_DSK_HW_LAYOUT: in fd_hw_layout.s */ // " + line)
            gone.add(m.group(1))
        else:
            lines.append(line)
    if gone:
        wr(p, "\n".join(lines))
    print("DS register layout: %d registers in fd_hw_layout.s, %d of them were in sim_vars.c" % (len(want), len(gone)), flush=True)
    return asm, names


def check_hw_layout(nm, binary, libntr_dir, whole=True):
    """Verify binary's DS register and palette layout via nm (ELF or Mach-O). Returns a list of problems ([] when ok).
    whole=False checks an individual fd_hw_layout.o object (which does not define the palette symbols)."""
    r = subprocess.run([nm, binary], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, universal_newlines=True)
    every = {}
    for l in r.stdout.splitlines():
        f = l.split()
        if len(f) in (3, 4) and f[-2] in "BbDdSsCc":
            n = f[-1]
            if n.startswith("_s_"):
                n = n[1:]
            every[n] = int(f[0], 16)
    bad = []
    if whole:
        if "s_reg_SND_SOUND0CNT" not in every:
            bad.append("no s_reg_SND_SOUND0CNT (stripped, or not this kit's libsim)")
        for x, y in (("s_HW_BG_PLTT", "s_HW_OBJ_PLTT"), ("s_HW_DB_BG_PLTT", "s_HW_DB_OBJ_PLTT")):
            if x not in every or y not in every or every[y] - every[x] != 0x200:
                bad.append("%s is not 0x200 bytes after %s" % (y, x))
    for name, words, _halves in G3X_TABLES:
        base = every.get("s_reg_G3X_%s_0" % name)
        for i in range(words):
            v = every.get("s_reg_G3X_%s_%d" % (name, i))
            if base is not None and v is not None and v != base + 4 * i:
                bad.append("3D table %s word %d at +0x%x" % (name, i, v - base))
    for modules, lo, hi in IO_BLOCKS:
        regs = {n: oz for m in modules for n, oz in io_regs(libntr_dir, m).items() if lo <= oz[0] < hi}
        base = {every[n] - regs[n][0] for n in regs if n in every}
        if len(base) > 1:
            bad.append("the %s registers are not at their DS offsets (%d bases)" % ("/".join(modules), len(base)))
    snd, gxs = every.get("s_reg_SND_SOUND0CNT"), every.get("s_reg_GXS_DB_DISPCNT")
    if snd is not None and gxs is not None and gxs - snd < 0xC00:
        bad.append("GXS_DB_DISPCNT is SOUND0CNT+0x%x, not >= +0xC00" % (gxs - snd))
    v = every.get("s_HW_DB_OBJ_VRAM")
    after = min((w for w in every.values() if v is not None and w > v), default=None)
    if v is None:
        bad.append("no s_HW_DB_OBJ_VRAM")
    elif after is not None and after - v < 0x40000:
        bad.append("s_HW_DB_OBJ_VRAM has 0x%x bytes before the next symbol, not 0x40000" % (after - v))
    return bad


# ---------------------------------------------------------------------------------------------------------------------
# SDL2, enet, fd_apple, libfdview

def download_resumable(url, dst, tries=12):
    """Download url to dst using HTTP Range requests to resume partial transfers. Returns True on completion."""
    total = None
    for _ in range(tries):
        have = os.path.getsize(dst) if os.path.exists(dst) else 0
        req = urllib.request.Request(url, headers={"Range": "bytes=%d-" % have} if have else {})
        try:
            with urllib.request.urlopen(req, timeout=120) as r:
                if have and r.status != 206:
                    have = 0
                if r.status == 206:
                    total = int(r.headers.get("Content-Range", "/0").rsplit("/", 1)[1] or 0) or total
                else:
                    total = int(r.headers.get("Content-Length", 0)) or total
                with open(dst, "ab" if have else "wb") as f:
                    while True:
                        block = r.read(1 << 20)
                        if not block:
                            break
                        f.write(block)
                if not total:
                    return True
        except Exception as e:
            print("download stopped at %d bytes (%s), retrying" % (os.path.getsize(dst) if os.path.exists(dst) else 0, e),
                  flush=True)
        if total and os.path.exists(dst) and os.path.getsize(dst) >= total:
            return True
    return False


def fetch_tgz(url, given, work, name):
    p = os.path.abspath(given) if given else os.path.join(work, name)
    if not os.path.exists(p):
        print("downloading %s" % url, flush=True)
        if not download_resumable(url, p + ".part"):
            sys.exit("download failed: %s" % url)
        os.replace(p + ".part", p)
    return p


def _sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def get_builder(work, given=None, *, eidos=False):
    """Return a FullDex Native Builder directory holding hgss/ and plat/.
    Uses given, FULLDEX_NATIVE_BUILDER, or downloads FullDex-Native-Builder-1.9.1-mac into work (hgss/, plat/ and optionally eidos/
    are extracted, with SHA-256 verification and HTTP Range resume)."""
    given = given or os.environ.get("FULLDEX_NATIVE_BUILDER")
    if given:
        b = os.path.abspath(given)
        for rel in ("plat/plat_build.py", "plat/plat_flags_linux.json", "plat/plat_sources_linux.txt", "hgss/hgss_build.py"):
            if not os.path.exists(os.path.join(b, rel)):
                sys.exit("error: no %s in builder %s" % (rel, b))
        return b
    b = os.path.join(work, BUILDER_NAME)
    if (os.path.exists(os.path.join(b, "plat", "plat_flags_linux.json"))
            and os.path.exists(os.path.join(b, "hgss", "hgss_build.py"))
            and (not eidos or os.path.isfile(os.path.join(b, "eidos", "host", "fulldex_hosted.c")))):
        return b
    print("step: builder", flush=True)
    tar = os.path.join(work, BUILDER_NAME + ".tar.xz")
    if not os.path.exists(tar) or _sha256(tar) != BUILDER_SHA256:
        part = tar + ".part"
        print("downloading %s" % BUILDER_URL, flush=True)
        if not download_resumable(BUILDER_URL, part):
            sys.exit("error: builder download did not finish (%s)" % part)
        os.replace(part, tar)
    got = _sha256(tar)
    if got != BUILDER_SHA256:
        sys.exit("error: builder archive SHA-256 is %s, expected %s" % (got, BUILDER_SHA256))
    tmp = os.path.join(work, "builder-unpack")
    shutil.rmtree(tmp, ignore_errors=True)
    os.makedirs(tmp)
    with tarfile.open(tar) as t:
        top = t.getmembers()[0].name.split("/")[0]
        parts = (["plat"], ["hgss"], ["eidos"]) if eidos else (["plat"], ["hgss"])
        want = [m for m in t.getmembers() if m.name.split("/")[1:2] in parts]
        if hasattr(tarfile, "data_filter"):
            t.extractall(tmp, members=want, filter="data")
        else:
            t.extractall(tmp, members=want)
    shutil.rmtree(b, ignore_errors=True)
    os.rename(os.path.join(tmp, top), b)
    shutil.rmtree(tmp, ignore_errors=True)
    return b


def unpack(tgz, work, prefix):
    found = [d for d in glob.glob(os.path.join(work, prefix + "*")) if os.path.isdir(d)]
    if found:
        return found[0]
    with tarfile.open(tgz) as tf:
        if hasattr(tarfile, "data_filter"):
            tf.extractall(work, filter="data")
        else:
            tf.extractall(work)
    found = [d for d in glob.glob(os.path.join(work, prefix + "*")) if os.path.isdir(d)]
    if not found:
        sys.exit("%s holds no %s* folder" % (tgz, prefix))
    return found[0]


def build_sdl2(t, work, tgz):
    """SDL2, static, for the target: WORK/sdl2-<os>-<arch>/{include/SDL2,lib/libSDL2.a}. Its disk audio driver (for
    tests: SDL_AUDIODRIVER=disk) and virtual joysticks are part of it."""
    src = unpack(fetch_tgz(SDL2_URL, tgz, work, os.path.basename(SDL2_URL)), work, "SDL2-")
    inst = os.path.join(work, "sdl2-%s-%s" % (t.os, t.arch))
    if os.path.exists(os.path.join(inst, "lib", "libSDL2.a")):
        return inst
    b = os.path.join(work, "sdl2-build-%s-%s" % (t.os, t.arch))
    cmd = ["cmake", "-S", src, "-B", b, "-DCMAKE_BUILD_TYPE=Release", "-DSDL_SHARED=OFF", "-DSDL_STATIC=ON",
           "-DSDL_TEST=OFF", "-DCMAKE_INSTALL_PREFIX=" + inst, "-DCMAKE_C_COMPILER=" + t.cc]
    if shutil.which("ninja"):
        cmd += ["-G", "Ninja"]
    if t.mac:
        cmd += ["-DCMAKE_OSX_ARCHITECTURES=" + t.arch, "-DCMAKE_OSX_DEPLOYMENT_TARGET=" + t.min]
    else:
        cmd += ["-DCMAKE_POSITION_INDEPENDENT_CODE=ON"]
    run(cmd)
    run(["cmake", "--build", b, "--target", "install", "--parallel"])
    return inst


def build_enet(t, work, tgz, out_lib, deps_inc):
    src = unpack(fetch_tgz(bak.ENET_URL, tgz, work, "enet.tar.gz"), work, "enet-")
    objs = []
    for f in ("callbacks", "compress", "host", "list", "packet", "peer", "protocol", "unix"):
        o = os.path.join(work, "enet-%s-%s-%s.o" % (f, t.os, t.arch))
        if not os.path.exists(o):
            run([t.cc] + t.tflags + ["-O2", "-DHAS_SOCKLEN_T=1", "-I" + os.path.join(src, "include"),
                                     "-c", os.path.join(src, f + ".c"), "-o", o])
        objs.append(o)
    if os.path.exists(out_lib):
        os.remove(out_lib)
    run([t.ar, "rcs", out_lib] + objs)
    dst = os.path.join(deps_inc, "enet")
    shutil.rmtree(dst, ignore_errors=True)
    shutil.copytree(os.path.join(src, "include", "enet"), dst)


def build_fdview(t, work, deps_inc, out_lib):
    """libfdview.a: FullDex's single-screen view (ntr_view.cpp with frontend/'s layouts and GPU compositor), the
    Android kit's, compiled for the target"""
    o = os.path.join(work, "ntr_view-%s-%s.o" % (t.os, t.arch))
    run([t.cxx] + t.tflags + ["-std=c++20", "-O2", "-ffunction-sections", "-fdata-sections", "-c",
                              "-I" + os.path.join(ANDROID_DIR, "fdx_sdl"), "-I" + ANDROID_DIR,
                              "-I" + os.path.join(REPO, "frontend"), "-I" + os.path.join(REPO, "melonDS", "src"),
                              "-I" + REPO, os.path.join(ANDROID_DIR, "ntr_view.cpp"), "-o", o])
    if os.path.exists(out_lib):
        os.remove(out_lib)
    run([t.ar, "rcs", out_lib, o])


def build_fdapple(t, work, out_lib):
    """libfdapple.a: glibc's fopencookie with Apple's funopen (tools/mac/fd_apple.c); a Mac only (glibc has it)"""
    o = os.path.join(work, "fd_apple-%s.o" % t.arch)
    run([t.cc] + t.tflags + ["-O2", "-c", os.path.join(MAC_TOOLS, "fd_apple.c"), "-o", o])
    if os.path.exists(out_lib):
        os.remove(out_lib)
    run([t.ar, "rcs", out_lib, o])


# ---------------------------------------------------------------------------------------------------------------------
# meson

def write_machine_file(path, t, deps_inc):
    common = t.tflags + ["-fno-common", "-Wno-everything", "-I" + deps_inc, "-I" + os.path.join(deps_inc, "SDL2")]
    cpu = "aarch64" if t.arch == "arm64" else "x86_64"
    wr(path, """[binaries]
c = '%s'
cpp = '%s'
ar = '%s'

[built-in options]
c_args = %r
cpp_args = %r
c_link_args = %r
cpp_link_args = %r

[host_machine]
system = '%s'
cpu_family = '%s'
cpu = '%s'
endian = 'little'
""" % (shutil.which(t.cc) or t.cc, shutil.which(t.cxx) or t.cxx, shutil.which(t.ar) or t.ar, common,
       common + ["-D_LIBCPP_DISABLE_AVAILABILITY"], t.tflags, t.tflags,
       "darwin" if t.mac else "linux", cpu, cpu))


def write_wrapper_meson(proj_dir):
    wr(os.path.join(proj_dir, "meson.build"),
       """project('fulldex-desktop-ntr', 'c', 'cpp', default_options: ['default_library=static', 'buildtype=release'])
subproject('libntr', default_options: [
    'build_target=desktop',
    'sdk_version_major=4',
    'card_game_code=' + get_option('card_game_code'),
    'card_maker_code=' + get_option('card_maker_code'),
])
subproject('libntrsystem', default_options: ['build_target=desktop'])
subproject('libntrwifi', default_options: ['build_target=desktop'])
subproject('libntrdwc', default_options: ['build_target=desktop'])
subproject('libvct', default_options: ['build_target=desktop'])
""")
    wr(os.path.join(proj_dir, "meson.options"),
       "option('card_game_code', type: 'string', value: '')\noption('card_maker_code', type: 'string', value: '01')\n")


def collect_archives(t, build_dir, out_lib_dir):
    """the archives in the Android kit's link order (bak.ORDER_HGSS), rebuilt as plain archives; libinit's crt0 apart"""
    found, crt0 = {}, None
    for root, _, files in os.walk(os.path.join(build_dir, "subprojects")):
        for f in files:
            if f == "libinit.a":
                crt0 = os.path.join(root, f)
            elif f.endswith(".a") and f != "libinit_arm7.a":
                found[f] = os.path.join(root, f)
    order = []
    for name in bak.ORDER_HGSS + sorted(set(found) - set(bak.ORDER_HGSS)):
        if name == "libfdview.a" or (name == "libfdapple.a" and t.mac):
            order.append(name)
        elif name in found:
            dst = os.path.join(out_lib_dir, name)
            d = os.path.dirname(found[name])
            if os.path.exists(dst):
                os.remove(dst)
            with open(found[name], "rb") as fh:
                thin = fh.read(8) == b"!<thin>\n"
            if not thin:   # (a whole archive, as meson makes them on a Mac: copied)
                shutil.copyfile(found[name], dst)
                order.append(name)
                continue
            members = [m for m in subprocess.check_output([t.ar, "t", found[name]], text=True).split("\n")
                       if m and not m.startswith("__.SYMDEF")]
            if members:
                subprocess.check_call([t.ar, "rcs", os.path.abspath(dst)] + members, cwd=d)
            else:
                run([t.ar, "rcs", dst])
            order.append(name)
    return order, crt0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", required=True, help="the kit's folder: OUT/hgss-heartgold/ and the others")
    ap.add_argument("--work", help="the build's own folder (default OUT-work); kept between builds")
    ap.add_argument("--os", dest="os_name", default=host_os(), choices=("macos", "linux"))
    ap.add_argument("--arch", default=host_arch(), choices=("arm64", "x86_64"))
    ap.add_argument("--games", default="heartgold,soulsilver,platinum")
    ap.add_argument("--reuse-subprojects", help="checkouts of libntr, libntrsystem, ... to copy (else cloned)")
    ap.add_argument("--firmware", help="a firmware.bin to put in each kit")
    ap.add_argument("--sdl2-tgz", help="SDL2-2.32.10.tar.gz (else downloaded)")
    ap.add_argument("--enet-tgz", help="enet 1.3.18's tarball (else downloaded)")
    ap.add_argument("--cc"); ap.add_argument("--cxx")
    a = ap.parse_args()
    if (a.os_name == "macos") != (host_os() == "macos"):
        sys.exit("a kit for %s is built on %s itself (macOS's kit on a Mac; Linux's on Linux or in Docker)" % (a.os_name, a.os_name))
    t = Target(a.os_name, a.arch, a.cc, a.cxx)
    out_root = os.path.abspath(a.out)
    work = os.path.abspath(a.work or (out_root + "-work"))
    os.makedirs(work, exist_ok=True)
    os.makedirs(out_root, exist_ok=True)

    proj_dir = os.path.join(work, "proj")
    sub_root = os.path.join(proj_dir, "subprojects")
    os.makedirs(proj_dir, exist_ok=True)
    bak.fetch_subprojects(sub_root, os.path.abspath(a.reuse_subprojects) if a.reuse_subprojects else None)
    before_reset = bak.reset_subprojects(sub_root)
    libntr_dir = os.path.join(sub_root, "libntr")
    calls = android_patch_order()
    for fn, arg, after in calls:
        if not after:
            fn(libntr_dir if arg == "libntr_dir" else sub_root)
    patch_meson_desktop(sub_root, t)
    for script in ("ntr_gles.py", "ntr_ios.py"):
        run([sys.executable, os.path.join(MAC_TOOLS, script), libntr_dir])
    for fn, arg, after in calls:
        if after:
            fn(libntr_dir if arg == "libntr_dir" else sub_root)
    patch_desktop_sources(libntr_dir, t)
    patch_desktop_hooks(libntr_dir, t)
    hw_asm, _ = patch_hw_layout(libntr_dir, t)
    bak.keep_unchanged_mtimes(before_reset)
    print("patches: %d of build_android_ntr_kit.py's, then the desktop's" % len(calls), flush=True)

    deps_inc = os.path.join(work, "deps-inc-%s-%s" % (t.os, t.arch))
    os.makedirs(deps_inc, exist_ok=True)
    sdl = build_sdl2(t, work, a.sdl2_tgz)
    shutil.rmtree(os.path.join(deps_inc, "SDL2"), ignore_errors=True)
    shutil.copytree(os.path.join(sdl, "include", "SDL2"), os.path.join(deps_inc, "SDL2"))
    enet_a = os.path.join(work, "libenet-%s-%s.a" % (t.os, t.arch))
    build_enet(t, work, a.enet_tgz, enet_a, deps_inc)
    fdview_a = os.path.join(work, "libfdview-%s-%s.a" % (t.os, t.arch))
    build_fdview(t, work, deps_inc, fdview_a)
    fdapple_a = os.path.join(work, "libfdapple-%s.a" % t.arch)
    if t.mac:
        build_fdapple(t, work, fdapple_a)

    machine = os.path.join(work, "desktop-%s-%s.ini" % (t.os, t.arch))
    write_machine_file(machine, t, deps_inc)
    write_wrapper_meson(proj_dir)
    for game in [g.strip() for g in a.games.split(",") if g.strip()]:
        if game not in GAME_SPECS:
            sys.exit("unknown game: %s" % game)
        kit_name, code, maker = GAME_SPECS[game]
        bdir = os.path.join(work, "build-%s-%s-%s" % (kit_name, t.os, t.arch))
        if not os.path.exists(os.path.join(bdir, "build.ninja")):
            run(["meson", "setup", bdir, proj_dir, "--cross-file", machine,
                 "-Dcard_game_code=%s" % code, "-Dcard_maker_code=%s" % maker])
        run(["ninja", "-C", bdir])
        kit = os.path.join(out_root, kit_name)
        shutil.rmtree(kit, ignore_errors=True)
        for d in ("lib", "obj", os.path.join("inc", "subprojects"), os.path.join("inc", "build", "subprojects")):
            os.makedirs(os.path.join(kit, d))
        order, crt0 = collect_archives(t, bdir, os.path.join(kit, "lib"))
        # (FULLDEX_DSK_HW_LAYOUT: the registers sim_vars.c no longer defines, into the kit's libsim.a)
        hw_s = os.path.join(work, "fd_hw_layout-%s-%s.s" % (t.os, t.arch))
        hw_o = os.path.join(work, "fd_hw_layout.o")
        wr(hw_s, hw_asm)
        run([t.cc] + t.tflags + ["-c", hw_s, "-o", hw_o])
        run([t.ar, "rs", os.path.join(kit, "lib", "libsim.a"), hw_o])
        shutil.copyfile(fdview_a, os.path.join(kit, "lib", "libfdview.a"))
        if t.mac:
            shutil.copyfile(fdapple_a, os.path.join(kit, "lib", "libfdapple.a"))
        shutil.copyfile(enet_a, os.path.join(kit, "lib", "libenet.a"))
        shutil.copyfile(os.path.join(sdl, "lib", "libSDL2.a"), os.path.join(kit, "lib", "libSDL2.a"))
        wr(os.path.join(kit, "lib", "order.txt"), "\n".join(order) + "\n")
        if crt0:
            members = [m for m in subprocess.check_output([t.ar, "t", crt0], text=True).split("\n")
                       if m.endswith(".o")]
            with open(crt0, "rb") as fh:
                crt0_thin = fh.read(8) == b"!<thin>\n"
            if crt0_thin:   # (a thin archive, as meson makes them on Linux, names its objects' paths: copied)
                shutil.copyfile(os.path.join(os.path.dirname(crt0), members[0]), os.path.join(kit, "obj", "ntr_crt0.o"))
            else:
                tmp = os.path.join(work, "crt0-x")
                shutil.rmtree(tmp, ignore_errors=True); os.makedirs(tmp)
                subprocess.check_call([t.ar, "x", os.path.abspath(crt0)] + members[:1], cwd=tmp)
                shutil.copyfile(os.path.join(tmp, members[0]), os.path.join(kit, "obj", "ntr_crt0.o"))
        for s in bak.REPOS:
            inc = os.path.join(sub_root, s, "include")
            if os.path.isdir(inc):
                shutil.copytree(inc, os.path.join(kit, "inc", "subprojects", s, "include"))
        shutil.copytree(os.path.join(libntr_dir, "gen"), os.path.join(kit, "inc", "subprojects", "libntr", "gen"),
                        ignore=shutil.ignore_patterns("*.c", "*.cpp", "*.py"))
        for root, _, files in os.walk(os.path.join(bdir, "subprojects", "libntr")):
            for f in files:
                if f.endswith(".h"):
                    rel = os.path.relpath(os.path.join(root, f), os.path.join(bdir, "subprojects"))
                    dst = os.path.join(kit, "inc", "build", "subprojects", rel)
                    os.makedirs(os.path.dirname(dst), exist_ok=True)
                    shutil.copyfile(os.path.join(root, f), dst)
        shutil.copytree(deps_inc, os.path.join(kit, "inc", "deps"))
        if a.firmware and os.path.exists(a.firmware):
            shutil.copyfile(a.firmware, os.path.join(kit, "firmware.bin"))
        lic = os.path.join(libntr_dir, "LICENSE")
        if os.path.exists(lic):
            shutil.copyfile(lic, os.path.join(kit, "LICENSE-libntr.txt"))
        wr(os.path.join(kit, "target.txt"), "os=%s\narch=%s\ndefs=%s\n" % (t.os, t.arch, " ".join(t.defs())))
        print("built desktop kit: %s (%s %s, %d archives)" % (kit, t.os, t.arch, len(order)), flush=True)


if __name__ == "__main__":
    main()

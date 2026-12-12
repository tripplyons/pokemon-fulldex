#!/usr/bin/env python3
"""tools/native/make_touch_hint.py -- tools/native/touch_hint.h, the hint for a screen played only by touch.

When such a screen turns the stick's touch cursor on, a card says how it is used (FullDex's glass card, as the
achievement card); the native games have no fonts, so its letters and icon are drawn here once, in each of the
interface's languages, with its own lettering (ui_settings.h), and kept as a header with the places of the card's
shapes (tools/native/ntr_render.h draws the shapes and the ink from it). Builds make_touch_hint.cpp with the
frontend's code and runs it. Run it again whenever the hint's words or the interface's letters change:

    python3 tools/native/make_touch_hint.py [CXX] [PREVIEW_FOLDER]
"""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
FRONT = os.path.join(ROOT, "frontend")
cxx = sys.argv[1] if len(sys.argv) > 1 else "g++"
sdl = subprocess.run(["sdl2-config", "--cflags"], capture_output=True, text=True).stdout.split()
with tempfile.TemporaryDirectory() as d:
    exe = os.path.join(d, "make_touch_hint")
    subprocess.check_call([cxx, "-std=c++20", "-O1", os.path.join(HERE, "make_touch_hint.cpp"),
                           os.path.join(FRONT, "launcher_fonts.cpp"), os.path.join(FRONT, "launcher_cjk.cpp"), "-I", FRONT,
                           "-I", os.path.join(ROOT, "melonDS", "src")] + sdl + ["-o", exe])
    subprocess.check_call([exe, os.path.join(HERE, "touch_hint.h")] + sys.argv[2:3])
print("wrote %s" % os.path.join(HERE, "touch_hint.h"))

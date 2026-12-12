#!/usr/bin/env python3
"""tools/native/make_sm_words.py -- tools/native/sm_words.h, BATTLE BUTTONS: SUN AND MOON's words for the native games.

The emulator draws the words with the launcher's font (frontend/sm_buttons_art.h); the native games have no fonts, so
the words are drawn here once, in each language the menus have them in, and kept as a header (tools/native/
ntr_render.h draws them from it). Builds make_sm_words.cpp with the frontend's font code and runs it. Run it again
whenever sm_buttons_art.h or its words change:

    python3 tools/native/make_sm_words.py [CXX]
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
    exe = os.path.join(d, "make_sm_words")
    subprocess.check_call([cxx, "-std=c++20", "-O1", os.path.join(HERE, "make_sm_words.cpp"),
                           os.path.join(FRONT, "launcher_fonts.cpp"), "-I", FRONT,
                           "-I", os.path.join(ROOT, "melonDS", "src")] + sdl + ["-o", exe])
    subprocess.check_call([exe, os.path.join(HERE, "sm_words.h")])
print("wrote %s" % os.path.join(HERE, "sm_words.h"))

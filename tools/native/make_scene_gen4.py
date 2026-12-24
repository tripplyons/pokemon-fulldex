#!/usr/bin/env python3
"""tools/native/make_scene_gen4.py -- frontend/scene_gen4.h from main.cpp.

HeartGold and SoulSilver are laid out by main.cpp's pickScene, from the functions that ran (the recompiler's probes,
and the overlays whose code ran) and the two screens. The native HeartGold and SoulSilver (libntr's simulator,
tools/native/ntr_scenes.py) lay them out with the same code: this tool writes it out as a header of its own,
Gen4ScenePicker, what it reads of main.cpp's state as its members or handed in (Gen4Probes: the probes by name, told
by the game as it runs: hgss_fixes.py's FD_Watch). Run it again whenever pickScene changes:

    python3 tools/native/make_scene_gen4.py [frontend/main.cpp] [frontend/scene_gen4.h]

--check: exit 1 if the header is not what main.cpp gives now (for the tests).
"""
import os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
args = [a for a in sys.argv[1:] if not a.startswith("--")]
SRC = args[0] if args else os.path.join(ROOT, "frontend", "main.cpp")
DST = args[1] if len(args) > 1 else os.path.join(ROOT, "frontend", "scene_gen4.h")
L = open(SRC, encoding="utf-8").read().split("\n")


def find(pattern, start=0):
    for i in range(start, len(L)):
        if re.match(pattern, L[i]):
            return i
    sys.exit("make_scene_gen4: no line like %r in %s" % (pattern, SRC))


def block_end(start, close):
    for i in range(start + 1, len(L)):
        if L[i] == close:
            return i
    sys.exit("make_scene_gen4: no end for the block at line %d" % (start + 1))


# the probes pickScene reads: `const int probeX = focusProbe("Name");` and arrays of them
s = find(r"^    const int probeStartMenu = focusProbe\(")
e = find(r"^    auto probeActive = \[&\]\(int probe\) \{$", s)
probes = []
for l in L[s:e]:
    m = re.match(r"^    const int (probe\w+)(\[\])? = (.*)$", l)
    if m:
        probes.append([m.group(1), bool(m.group(2)), m.group(3)])
    elif probes and not l.lstrip().startswith("//") and l.strip():
        probes[-1][2] += " " + l.strip()

s = find(r"^    auto pickScene = \[&\]\(bool cursorInUse, float viewWidth, const ScreenImage\* screens\) \{$")
e = block_end(s, "    };")
SUBS = [
    (r"\bAutoFocus::Blank\b", "ScreenBlank"),
    (r"\bfocus\.manualFlip\b", "manualFlip"),
    (r"\bfocus\.wantBottom\b", "wantBottom"),
    (r"\brc_current_frame\(\)", "frame"),
    (r"\brc_probe_last_frame\(", "ProbeLast("),
    (r"\bnds->GPU\.GPU2D_A\b", "engA"),
    (r"\bnds->GPU\.GPU2D_B\b", "engB"),
]
body = []
for l in L[s + 1:e]:
    for a, b in SUBS:
        l = re.sub(a, b, l)
    body.append(l)

decl, find_ = [], []
for name, arr, init in probes:
    init = init.rstrip(";")
    decl.append("    std::vector<int> %s;" % name if arr else "    int %s = -1;" % name)
    find_.append("        %s = %s;" % (name, init))
decl.append("")
decl.append("    // (main.cpp's probes, found by name once the watch has the names)")
decl.append("    void FindProbes()")
decl.append("    {")
decl.extend(find_)
decl.append("        envProbeFieldMap = probeFieldMap;")
decl.append("        probeStartMenuWaitEnv = probeStartMenuWait;")
decl.append("    }")

text = """// frontend/scene_gen4.h -- written by tools/native/make_scene_gen4.py from main.cpp: do not edit, run it again.
//
// HeartGold's and SoulSilver's layouts as main.cpp's pickScene chooses them, for a program with no melonDS (the native
// HeartGold and SoulSilver on libntr: tools/native/ntr_scenes.py). The probes are the game functions of the same
// names, told by the game (Gen4Watch); what pickScene reads of main.cpp's state is the picker's own, or handed in.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "hgsswide.h"
#include "merged.h"
#include "scene_gen4_env.h"
#include "platinum.h"

struct Gen4ScenePicker : Gen4PickerEnv
{
%s

    Scene Pick(bool cursorInUse, float viewWidth, const ScreenImage* screens)
    {
%s
    }
};
""" % ("\n".join(decl), "\n".join(body))

if "--check" in sys.argv:
    old = open(DST, encoding="utf-8").read() if os.path.exists(DST) else ""
    sys.exit(0 if old == text else 1)
open(DST, "w", encoding="utf-8", newline="\n").write(text)
print("wrote %s (%d lines, %d probes)" % (DST, text.count("\n"), len(probes)))

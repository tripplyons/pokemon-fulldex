#!/usr/bin/env python3
"""tools/native/make_scene_gen4battle.py -- frontend/scene_gen4battle.h from main.cpp.

A Gen 4 battle (Platinum, HeartGold, SoulSilver) choosing a command or a move is laid out by main.cpp's gen4BattleInput:
the message box in the left of the band below the battle, the touch screen's buttons rearranged in the right of it,
BATTLE BUTTONS: SUN AND MOON, the YES / NO panel. The native games (libntr's simulator, tools/native/ntr_scenes.py)
lay it out with the same code: this tool writes it out as a header of its own, Gen4BattleInput, the state it reads in
main.cpp handed in by reference. Run it again whenever gen4BattleInput changes:

    python3 tools/native/make_scene_gen4battle.py [frontend/main.cpp] [frontend/scene_gen4battle.h]

--check: exit 1 if the header is not what main.cpp gives now (for the tests).
"""
import os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
args = [a for a in sys.argv[1:] if not a.startswith("--")]
SRC = args[0] if args else os.path.join(ROOT, "frontend", "main.cpp")
DST = args[1] if len(args) > 1 else os.path.join(ROOT, "frontend", "scene_gen4battle.h")
L = open(SRC, encoding="utf-8").read().split("\n")


def find(pattern, start=0):
    for i in range(start, len(L)):
        if re.match(pattern, L[i]):
            return i
    sys.exit("make_scene_gen4battle: no line like %r in %s" % (pattern, SRC))


def block_end(start, close):
    for i in range(start + 1, len(L)):
        if L[i] == close:
            return i
    sys.exit("make_scene_gen4battle: no end for the block at line %d" % (start + 1))


s = find(r"^    auto gen4BattleInput = \[&\]\(float viewWidth, const ScreenImage\* screens\) \{$")
e = block_end(s, "    };")
SUBS = [
    (r"\bAutoFocus::Blank\b", "ScreenBlank"),
]
body = []
for l in L[s + 1:e]:
    for a, b in SUBS:
        l = re.sub(a, b, l)
    body.append(l)
left = [l for l in body if re.search(r"\bnds\b|\bg_[A-Za-z]|\bcfg\.|\bfocus\.|\bopt\.", l) and not l.lstrip().startswith("//")]
if left:
    sys.exit("make_scene_gen4battle: main.cpp state not handed in:\n  " + "\n  ".join(x.strip() for x in left))

text = """// frontend/scene_gen4battle.h -- written by tools/native/make_scene_gen4battle.py from main.cpp: do not edit, run it again.
//
// A Gen 4 battle (Platinum, HeartGold, SoulSilver) choosing a command or a move, as main.cpp's gen4BattleInput lays
// it out, for a program with no melonDS (the native games on libntr: tools/native/ntr_scenes.py). The state it reads
// in main.cpp is handed in by reference.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "dpptwide.h"
#include "hgsswide.h"
#include "merged.h"
#include "platinum.h"
#include "sm_buttons.h"
#include "ds_hack_profiles.h"
#include "gamecode.h"

struct Gen4BattleInput
{
    FuncWatch& funcWatch;
    PtFuncs& pt;
    uint32_t& frame;
    uint32_t& battleStripUntil;
    uint32_t& battleMovesUntil;
    const std::string& gameCode;
    int& battleSel;
    bool& battleFightOnly;
    bool& battleMega;
    int& battleUnknown;

    Scene operator()(float viewWidth, const ScreenImage* screens)
    {
%s
    }
};
""" % "\n".join(body)

if "--check" in sys.argv:
    old = open(DST, encoding="utf-8").read() if os.path.exists(DST) else ""
    sys.exit(0 if old == text else 1)
open(DST, "w", encoding="utf-8", newline="\n").write(text)
print("wrote %s (%d lines)" % (DST, text.count("\n")))

#!/usr/bin/env python3
"""ntr_scenes.py -- FullDex's single-screen layouts in libntr's simulator, for the native DS games built on libntr
(Platinum, HeartGold, SoulSilver). Idempotent.

The layouts are the emulator's own (frontend/scene_gen5.h, scene_gen4battle.h, scene_settle.h: main.cpp's
pickSceneBw2 and gen4BattleInput, made into headers by make_scene_gen5.py and make_scene_gen4battle.py), chosen from
the game functions that ran (the game tells them: FD_Watch, put in by plat_fixes.py) and the two screens, as eidos's
native Black and White do (host/fdx_view.cpp). tools/native/ntr_view.h runs them; tools/native/ntr_render.h draws
the layout with the simulator's OpenGL (the pieces of each screen, plain rectangles, their outlines). Both and the
FullDex headers they need are copied into the simulator (libraries/sim/src/fdx/), so the simulator builds on its own.

What this changes in the simulator:
  sim_main.cpp   the layout drawn instead of the top screen alone, the battle strip's keys, DrawEngine able to leave
                 layers out and to draw a screen again in one frame without making its sprites again
  sim_Input.cpp  a touch goes where the layout put the touch screen

    ntr_scenes.py SIM_DIR [--check]    (SIM_DIR: subprojects/libntr/libraries/sim, or its src/sim_main.cpp)
"""
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
FRONT = os.path.join(ROOT, "frontend")
MARK = "FULLDEX_SCENES"

HEADERS = ["belowscreen.h", "bw1.h", "ds_hack_profiles.h", "funcwatch.h", "gamecode.h", "gen5strip.h", "hgsswide.h", "dpptwide.h", "merged.h",
           "ndsoverlays.h", "platinum.h", "regional_profiles.h", "scene_gen5.h", "scene_gen4battle.h",
           "scene_settle.h", "sm_buttons.h", "scene_gen4.h", "scene_gen4_env.h"]
MELON = ["SsrEdge.h", "sha1/sha1.h", "sha1/sha1.hpp"]
OWN = ["ntr_view.h", "ntr_render.h", "sm_words.h", "touch_hint.h"]

# --- sim_main.cpp ---
DECL_ANCHOR = 'extern "C" void FD_QuitToLauncher(void);'
DECL = """/* FULLDEX_SCENES: FullDex's layouts (fdx/ntr_render.h): the view drawing this frame, the layers DrawEngine leaves
   out, the picture DrawScreenQuad makes (1 the wide top, 2 the top at 256x192, 3 the touch screen at 256x192), the
   render frame's number (DrawEngine makes a screen's sprites once a frame) */
static int s_fdViewOn = 0, s_fdQuadMode = 0, s_fdSunMoon = 0;
static unsigned char s_fdDrop = 0;
static unsigned s_fdFrameNo = 0;
static double s_fdDE[5]; /* (DrawEngine's parts, ms: FULLDEX_SCENE_TIMES) */
static void FD_DrawBG(u8 bgNum, u8 bgMode, u8 bg03D, u8 isSub); /* (fdx/ntr_render.h: G2SIM_DrawBG, text layers faster) */
static void FD_ViewFrameEarly(); /* (fdx/ntr_render.h: before the frame's 3D is sent) */
static void FD_TexHalfSend(int key, bool top, const void *src); /* (fdx/ntr_render.h: sent where it changed) */
static void FD_EngineTextures(int isSub); /* (fdx/ntr_render.h: each engine its own layer and sprite textures) */
static int s_fdNoGL = 0; /* (DrawEngine makes the screen's layers on the processor only: nothing sent or drawn) */
static void FD_UploadBG(u8 bgNum, u8 isSub); static bool FD_BGSent(u8 bgNum, u8 isSub); /* (fdx/ntr_render.h) */
static void FD_ModeQuad(int mode) {
  const float k = FD_K();
  const float s0 = mode == 1 ? -k : 0.0f, s1 = mode == 1 ? 1.0f + k : 1.0f;
  const float t0 = mode == 3 ? 0.0f : 0.5f, t1 = mode == 3 ? 0.5f : 1.0f;
  const float v[6][4] = {{-1, -1, s0, t0}, {-1, 1, s0, t1}, {1, -1, s1, t0}, {1, -1, s1, t0}, {1, 1, s1, t1}, {-1, 1, s0, t1}};
  for (int i = 0; i < 6; i++) {
    s_fdQuad[i] = {};
    s_fdQuad[i].x = v[i][0]; s_fdQuad[i].y = v[i][1]; s_fdQuad[i].z = 1.0f;
    s_fdQuad[i].s = v[i][2]; s_fdQuad[i].t = v[i][3];
  }
}
"""

INI_OLD = """      if (!strncmp(line, "Fps60=", 6)) g_fdInterpOn = atoi(line + 6) ? 1 : 0; /* FULLDEX_INTERP */"""
INI_NEW = INI_OLD + """
      if (!strncmp(line, "SunMoonButtons=", 15)) s_fdSunMoonIni = atoi(line + 15); /* FULLDEX_SCENES */"""
INI_DECL_OLD = "static void FD_LoadWideSettings() {"
INI_DECL_NEW = "static int s_fdSunMoonIni = 0; /* FULLDEX_SCENES */\n" + INI_DECL_OLD

QUAD_OLD = "if (g_fdLayoutWide) { FD_BuildQuad(); quadArray = s_fdQuad; arrayCount = 6; } /* FULLDEX_WIDE */"
QUAD_NEW = QUAD_OLD + "\n  if (s_fdQuadMode) { FD_ModeQuad(s_fdQuadMode); quadArray = s_fdQuad; arrayCount = 6; } /* FULLDEX_SCENES */"

BG_OLD = "  bgMode = (u8)(dispcnt & 0x7);\n"
BG_NEW = BG_OLD + ("  for (int fdB = 0; fdB < 4; fdB++) if (s_fdDrop & (1 << fdB)) bgEnabled[fdB] = 0; /* FULLDEX_SCENES */\n"
                   "  if ((s_fdDrop & 0x40) && bg0as3d) bgEnabled[0] = 0; /* FULLDEX_SCENES: the 3D */\n"
                   "  if ((s_fdDrop & 0x80) && !bg0as3d) bgEnabled[0] = 0; /* FULLDEX_SCENES: the 3D alone */\n")
BD1_OLD = "  backdropVec[3] = 1.0f;\n"
BD1_NEW = "  backdropVec[3] = (s_fdDrop & 0x20) ? 0.0f : 1.0f; /* FULLDEX_SCENES */\n"
BD2_OLD = "                     (float)backdropB / 255.0f, 1.0f);"
BD2_NEW = "                     (float)backdropB / 255.0f, (s_fdDrop & 0x20) ? 0.0f : 1.0f); /* FULLDEX_SCENES */"
OBJ_OLD = "    if (fdUsed[isSub][i]) {\n      glBindTexture(GL_TEXTURE_2D, s_objTextureId[i]);"
OBJ_NEW = ("    if (fdUsed[isSub][i] && !(s_fdDrop & 0x10)) { /* FULLDEX_SCENES */\n      glBindTexture(GL_TEXTURE_2D, s_objTextureId[i]);\n"
           "      static unsigned fdObjUp[2][4] = {{~0u, ~0u, ~0u, ~0u}, {~0u, ~0u, ~0u, ~0u}}; /* FULLDEX_SCENES: sent once a frame (a screen drawn again keeps them) */\n"
           "      if (fdObjUp[isSub][i] != s_fdFrameNo && ((fdObjUp[isSub][i] = s_fdFrameNo), true))")
ONCE1_OLD = "  memset(fdUsed[isSub], 0, 5);\n"
ONCE1_NEW = ("  static unsigned fdObjFrame[2] = {~0u, ~0u}; /* FULLDEX_SCENES: a screen drawn again this frame keeps its sprites */\n"
             "  const bool fdObjAgain = fdObjFrame[isSub] == s_fdFrameNo; fdObjFrame[isSub] = s_fdFrameNo;\n"
             "  if (!fdObjAgain) {\n" + ONCE1_OLD)
ONCE2_OLD = "\n  int drawnOAMs = 0;\n"
BGONCE_OLD = "      G2SIM_DrawBG(bgOrder[i], bgMode, bg0as3d, isSub);\n"
BGONCE_NEW = ("      if (fdBgAgain) { if (!s_fdNoGL && !FD_BGSent(bgOrder[i], isSub)) FD_UploadBG(bgOrder[i], isSub); /* (made earlier without being sent) */\n"
              "        else { glActiveTexture(GL_TEXTURE0 + s_bgTexUnits[bgOrder[i]]); glBindTexture(GL_TEXTURE_2D, s_bgTextureId[bgOrder[i]]); } } else"
              " /* FULLDEX_SCENES: a screen's backgrounds drawn once a frame, its textures used again */\n"
              "      FD_DrawBG(bgOrder[i], bgMode, bg0as3d, isSub); /* FULLDEX_SCENES: text layers a tile row at a time (fdx/ntr_render.h) */\n")
BGFRAME_OLD = "  // Draw the BGs\n"
BGFRAME_NEW = ("  static unsigned fdBgFrame[2] = {~0u, ~0u}; /* FULLDEX_SCENES: drawn with all its layers this frame already */\n"
               "  const bool fdBgAgain = fdBgFrame[isSub] == s_fdFrameNo; if (!s_fdDrop) fdBgFrame[isSub] = s_fdFrameNo;\n" + BGFRAME_OLD)
WIN_OLD = "  if (fdUsed[isSub][4]) {\n    glBindTexture(GL_TEXTURE_2D, objWindowTextureId);"
WIN_NEW = (WIN_OLD + "\n    static unsigned fdWinUp[2] = {~0u, ~0u}; /* FULLDEX_SCENES: sent once a frame */\n"
           "    if (fdWinUp[isSub] != s_fdFrameNo && ((fdWinUp[isSub] = s_fdFrameNo), true))")
ONCE2_NEW = "\n  } /* FULLDEX_SCENES */\n  int drawnOAMs = 0;\n"


BOOT_OLD = '  if (g_fdFrameNo <= 4 || g_fdFrameNo % 600 == 0) { char b[48]; snprintf(b, sizeof b, "frame %u", g_fdFrameNo); FD_Boot(b); }\n'
BOOT_NEW = ('  if (g_fdFrameNo <= 4 || g_fdFrameNo % 600 == 0) { char b[48]; snprintf(b, sizeof b, "frame %u", g_fdFrameNo);'
            ' if (g_fdFrameNo <= 4) FD_Boot(b); else FD_WriteLater(nullptr, b); }'
            ' /* FULLDEX_SCENES: the line every 600 frames written by a thread of its own (fdx/ntr_render.h): its fsync on the SD card missed frames */\n')
SLOW0_OLD = "  if (fdLastEnd) fdAcc[9] += fdG0 - fdLastEnd;\n"
SLOW0_NEW = SLOW0_OLD + "  if (fdLastEnd) FD_SlowPart(0, fdG0 - fdLastEnd); /* FULLDEX_SCENES: slow-frame lines (FULLDEX_SCENE_TIMES) */\n"
SLOW1_OLD = "  fdAcc[12] += fdNs() - fdW0;\n"
SLOW1_NEW = "  FD_SlowPart(1, fdNs() - fdW0); /* FULLDEX_SCENES */\n" + SLOW1_OLD
SLOW2_OLD = "  fdAcc[8] += fdNs() - fd3;\n"
SLOW2_NEW = "  FD_SlowPart(2, fdNs() - fd3); /* FULLDEX_SCENES */\n" + SLOW2_OLD
SLOW3_OLD = "    fdAcc[7] += fdNs() - fdT;\n"
SLOW3_NEW = "    FD_SlowPart(3, fdNs() - fdT); /* FULLDEX_SCENES */\n" + SLOW3_OLD
DEIN_OLD = "static void DrawEngine(BOOL isSub) {\n"
DEIN_NEW = DEIN_OLD + "  FD_EngineTextures(isSub ? 1 : 0); /* FULLDEX_SCENES: each engine its own layer and sprite textures */\n"
OBJUP_OLD = ("      glTexSubImage2D(GL_TEXTURE_2D, 0, 0, fdTop ? SIM_NDS_SCREEN_HEIGHT : 0, SIM_NDS_SCREEN_WIDTH,\n"
             "                      SIM_NDS_SCREEN_HEIGHT, GL_RGBA, GL_UNSIGNED_BYTE, (void *)(fdObjBuf[i] + fdOff));")
OBJUP_NEW = "      FD_TexHalfSend(4 + i, fdTop, (const void *)(fdObjBuf[i] + fdOff)); /* FULLDEX_SCENES: the rows that changed */"
WINUP_OLD = ("    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, fdTop ? SIM_NDS_SCREEN_HEIGHT : 0, SIM_NDS_SCREEN_WIDTH,\n"
             "                    SIM_NDS_SCREEN_HEIGHT, GL_RGBA, GL_UNSIGNED_BYTE, (void *)(fdWinBuf + fdOff));")
WINUP_NEW = "    FD_TexHalfSend(8, fdTop, (const void *)(fdWinBuf + fdOff)); /* FULLDEX_SCENES: the rows that changed */"

INCLUDE_ANCHOR = "/* FULLDEX_PROF */\n"
QUIT_OLD = '  FD_ShutTrace("stop: render thread ended");\n'
QUIT_NEW = QUIT_OLD + "  FD_StopSceneWorkers(); /* FULLDEX_SCENES */\n"

INCLUDE = '#include "fdx/ntr_render.h" /* FULLDEX_SCENES */\n'

DRAW1_OLD = "    if (fdDrawMain) DrawEngine(FALSE);\n"
DRAW1_NEW = ("    s_fdFrameNo++; s_fdSunMoon = s_fdSunMoonIni; /* FULLDEX_SCENES: the layout, or as before */\n"
             "    const bool fdScenes = FD_ViewFrame(viewX, viewY, viewWidth, viewHeight, windowHeight);\n"
             "    if (!fdScenes && fdDrawMain) DrawEngine(FALSE);\n")
DRAW2_OLD = "    if (fdDrawSub) DrawEngine(TRUE);\n"
DRAW2_NEW = "    if (!fdScenes && fdDrawSub) DrawEngine(TRUE);\n"
SHIFT_OLD = "      (g_fdLayoutWide && !g_fdShowBottom && g_fdStartMenuOpen && fdMainTop) ? FD_K() : 0.0f); }"
SHIFT_NEW = "      (g_fdLayoutWide && !g_fdShowBottom && g_fdStartMenuOpen && fdMainTop && !s_fdQuadMode) ? FD_K() : 0.0f); } /* FULLDEX_SCENES */"
KEYS_OLD = "    FD_TestKeys(); /* FULLDEX_SHOT */\n"
KEYS_NEW = KEYS_OLD + "    FD_ViewKeys(); /* FULLDEX_SCENES */\n"

# (DrawEngine's parts timed for FULLDEX_SCENE_TIMES: the sprites made, the backgrounds, the sprites sent, the rest
# before the draw, the draw; s_fdDE, written by fdx/ntr_render.h)
DE0_OLD = "  // Draw the Sprites (FULLDEX_2DFAST: skip empty priority passes, clear/upload one half)\n"
DE0_NEW = "  const Uint64 fdDe0 = SDL_GetPerformanceCounter(); /* FULLDEX_SCENES: DrawEngine's parts timed (s_fdDE) */\n" + DE0_OLD
DE1_OLD = "  // Draw the BGs\n"
DE1_NEW = "  const Uint64 fdDe1 = SDL_GetPerformanceCounter(); /* FULLDEX_SCENES */\n" + DE1_OLD
DE2_OLD = "  // write all OAMs to the textures based on their priorities"
DE2_NEW = ("  const Uint64 fdDe2 = SDL_GetPerformanceCounter(); /* FULLDEX_SCENES */\n"
           "  if (s_fdNoGL) return; /* FULLDEX_SCENES: the layers made on the processor, nothing sent or drawn */\n" + DE2_OLD)
DE3_OLD = "  // Setup the OBJWindow texture\n"
DE3_NEW = "  const Uint64 fdDe3 = SDL_GetPerformanceCounter(); /* FULLDEX_SCENES */\n" + DE3_OLD
DE4_OLD = "  glBindBuffer(GL_ARRAY_BUFFER, g2vertexBuffer);\n  DrawScreenQuad();\n"
DE4_NEW = ("  const Uint64 fdDe4 = SDL_GetPerformanceCounter(); /* FULLDEX_SCENES */\n" + DE4_OLD +
           "  { const double fdF = 1000.0 / (double)SDL_GetPerformanceFrequency(); const Uint64 fdDe5 = SDL_GetPerformanceCounter(); /* FULLDEX_SCENES */\n"
           "    s_fdDE[0] += (fdDe1 - fdDe0) * fdF; s_fdDE[1] += (fdDe2 - fdDe1) * fdF; s_fdDE[2] += (fdDe3 - fdDe2) * fdF;\n"
           "    s_fdDE[3] += (fdDe4 - fdDe3) * fdF; s_fdDE[4] += (fdDe5 - fdDe4) * fdF; }\n")
EARLY_OLD = "  g3State.GetGlRenderer()->FlushFrame(); /* FULLDEX_G3BATCH, render thread */\n"
EARLY_NEW = "  FD_ViewFrameEarly(); /* FULLDEX_SCENES: last frame's 3D alone read before this frame's 3D is sent */\n" + EARLY_OLD
MAIN_PAIRS = [(INI_DECL_OLD, INI_DECL_NEW), (INI_OLD, INI_NEW), (QUAD_OLD, QUAD_NEW), (BG_OLD, BG_NEW),
              (BD1_OLD, BD1_NEW), (BD2_OLD, BD2_NEW), (OBJ_OLD, OBJ_NEW), (WIN_OLD, WIN_NEW), (OBJUP_OLD, OBJUP_NEW), (WINUP_OLD, WINUP_NEW), (DEIN_OLD, DEIN_NEW), (SLOW0_OLD, SLOW0_NEW), (SLOW1_OLD, SLOW1_NEW), (SLOW2_OLD, SLOW2_NEW), (SLOW3_OLD, SLOW3_NEW), (BOOT_OLD, BOOT_NEW), (ONCE1_OLD, ONCE1_NEW), (ONCE2_OLD, ONCE2_NEW),
              (BGFRAME_OLD, BGFRAME_NEW), (BGONCE_OLD, BGONCE_NEW), (DRAW1_OLD, DRAW1_NEW), (DRAW2_OLD, DRAW2_NEW), (KEYS_OLD, KEYS_NEW), (SHIFT_OLD, SHIFT_NEW),
              (DE0_OLD, DE0_NEW), (DE1_OLD, DE1_NEW), (DE2_OLD, DE2_NEW), (DE3_OLD, DE3_NEW), (DE4_OLD, DE4_NEW), (EARLY_OLD, EARLY_NEW), (QUIT_OLD, QUIT_NEW)]

# --- sim_Input.cpp ---
TOUCH_OLD = "  const u32 * touchPanelCoords = SIM_GetTouchPanelCoords();\n"
TOUCH_NEW = """  { /* FULLDEX_SCENES: where the layout put the touch screen (fdx/ntr_render.h; -1: no layouts, as before) */
    int fdTx = 0, fdTy = 0;
    const int fdT = FD_ViewTouch(x, y, &fdTx, &fdTy);
    if (fdT > 0) { s_tpData.x = (u16)fdTx; s_tpData.y = (u16)fdTy; return; }
    if (fdT == 0) { s_tpData.validity = 0; s_tpData.touch = 0; return; }
  }
""" + TOUCH_OLD
TOUCH_DECL_OLD = "extern TPData s_tpData;\n"
TOUCH_DECL_NEW = TOUCH_DECL_OLD + 'extern "C" int FD_ViewTouch(int x, int y, int *tx, int *ty); /* FULLDEX_SCENES */\n'
INPUT_PAIRS = [(TOUCH_DECL_OLD, TOUCH_DECL_NEW), (TOUCH_OLD, TOUCH_NEW)]

# (an earlier version of this tool: its changes taken out first)
OLD_MARK = "FULLDEX_SCENES: the screen the game is in"


# --- fs/src/fs_file.c (FULLDEX_ROMFILE's reads of the game's files from the player's ROM) ---
# One handle on the ROM for every file, and the ROM's parts kept in memory once read (128 KB blocks, at most 32 MB,
# the least recently used given up first): each file the game opened opened the 128 MB ROM on the SD card again and
# read it from there, 38 ms of the game's frame on the Switch when the X menu opened. FULLDEX_ROMCACHE=0: as before.
ROMREAD_OLD = """static long FD_RomRead(void *c, char *buf, size_t n) {
  FdRomWin *w = (FdRomWin *)c;
  if (w->pos >= (long)w->size) return 0;
  if (n > w->size - (size_t)w->pos) n = w->size - (size_t)w->pos;
  if (fseek(w->f, (long)w->off + w->pos, SEEK_SET) != 0) return -1;
  size_t r = fread(buf, 1, n, w->f);
  w->pos += (long)r;
  return (long)r;
}
"""
ROMREAD_NEW = """/* FULLDEX_ROMCACHE (tools/native/ntr_scenes.py): one handle on the ROM for every file, its parts kept in memory */
#include <time.h>
#define FD_RC_BLOCK (128u * 1024u)
#define FD_RC_MAX 256
typedef struct { unsigned blk, stamp, len; unsigned char *data; } FdRcEnt;
static FdRcEnt s_fdRc[FD_RC_MAX];
static int s_fdRcN = 0, s_fdRcOn = -1;
static unsigned s_fdRcClock = 0;
static FILE *s_fdRcF = NULL;
static volatile char s_fdRcLock = 0;
static int FD_RcOn(void) {
  if (s_fdRcOn < 0) { const char *e = getenv("FULLDEX_ROMCACHE"); s_fdRcOn = !(e && !strcmp(e, "0")); }
  return s_fdRcOn;
}
static FdRcEnt *FD_RcGet(unsigned blk) { /* (the lock held) */
  for (int i = 0; i < s_fdRcN; i++)
    if (s_fdRc[i].blk == blk) { s_fdRc[i].stamp = ++s_fdRcClock; return &s_fdRc[i]; }
  if (!s_fdRcF && !(s_fdRcF = fopen(s_fdRomPath, "rb"))) return NULL;
  FdRcEnt *e;
  if (s_fdRcN < FD_RC_MAX) { e = &s_fdRc[s_fdRcN++]; e->data = NULL; }
  else { e = &s_fdRc[0]; for (int i = 1; i < FD_RC_MAX; i++) if (s_fdRc[i].stamp < e->stamp) e = &s_fdRc[i]; }
  if (!e->data && !(e->data = (unsigned char *)malloc(FD_RC_BLOCK))) { e->blk = ~0u; e->len = 0; return NULL; }
  e->blk = blk; e->stamp = ++s_fdRcClock; e->len = 0;
  if (fseek(s_fdRcF, (long)blk * (long)FD_RC_BLOCK, SEEK_SET) == 0) e->len = (unsigned)fread(e->data, 1, FD_RC_BLOCK, s_fdRcF);
  if (!e->len) { e->blk = ~0u; return NULL; }
  return e;
}
static long FD_RomRead(void *c, char *buf, size_t n) {
  FdRomWin *w = (FdRomWin *)c;
  if (w->pos >= (long)w->size) return 0;
  if (n > w->size - (size_t)w->pos) n = w->size - (size_t)w->pos;
  if (w->f) { /* FULLDEX_ROMCACHE=0: straight from the ROM, as before */
    if (fseek(w->f, (long)w->off + w->pos, SEEK_SET) != 0) return -1;
    size_t r = fread(buf, 1, n, w->f);
    w->pos += (long)r;
    return (long)r;
  }
  while (__atomic_test_and_set(&s_fdRcLock, __ATOMIC_ACQUIRE)) { struct timespec ts = { 0, 50000 }; nanosleep(&ts, NULL); }
  size_t done = 0;
  while (done < n) {
    const unsigned abs = w->off + (unsigned)w->pos, o = abs % FD_RC_BLOCK;
    FdRcEnt *e = FD_RcGet(abs / FD_RC_BLOCK);
    if (!e || o >= e->len) break;
    size_t k = e->len - o;
    if (k > n - done) k = n - done;
    memcpy(buf + done, e->data + o, k);
    done += k; w->pos += (long)k;
  }
  __atomic_clear(&s_fdRcLock, __ATOMIC_RELEASE);
  return done ? (long)done : -1;
}
"""
ROMCLOSE_OLD = "static int FD_RomClose(void *c) { FdRomWin *w = (FdRomWin *)c; fclose(w->f); free(w); return 0; }\n"
ROMCLOSE_NEW = "static int FD_RomClose(void *c) { FdRomWin *w = (FdRomWin *)c; if (w->f) fclose(w->f); free(w); return 0; } /* FULLDEX_ROMCACHE */\n"
ROMOPEN_OLD = """    w->f = fopen(s_fdRomPath, "rb");
    if (!w->f) { free(w); return NULL; }
"""
ROMOPEN_NEW = """    w->f = FD_RcOn() ? NULL : fopen(s_fdRomPath, "rb"); /* FULLDEX_ROMCACHE: the shared handle when on */
    if (!FD_RcOn() && !w->f) { free(w); return NULL; }
"""
ROMOPEN2_OLD = "    if (!r) { fclose(w->f); free(w); }\n"
ROMOPEN2_NEW = "    if (!r) { if (w->f) fclose(w->f); free(w); } /* FULLDEX_ROMCACHE */\n"
FS_PAIRS = [(ROMREAD_OLD, ROMREAD_NEW), (ROMCLOSE_OLD, ROMCLOSE_NEW), (ROMOPEN_OLD, ROMOPEN_NEW), (ROMOPEN2_OLD, ROMOPEN2_NEW)]


def patch(path, pairs, extra=None, check=False):
    s = open(path, encoding="utf-8", newline="").read()
    if OLD_MARK in s:
        sys.exit("%s: has the first version's scenes: start from the file without them (%s.pre-scenes)" % (path, path))
    todo = [(o, n) for o, n in pairs if n not in s]
    bad = [o.strip().splitlines()[0] for o, _ in todo if s.count(o) != 1]
    if bad:
        sys.exit("%s: not the expected source (%s)" % (path, "; ".join(bad)))
    if extra and extra[1] not in s:
        if s.count(extra[0]) != 1:
            sys.exit("%s: not the expected source (%s)" % (path, extra[0].strip()))
    if check:
        print("%s: ok" % path)
        return
    for o, n in todo:
        s = s.replace(o, n)
    if extra and extra[1] not in s:
        a, ins, before = extra
        s = s.replace(a, ins + a) if before else s.replace(a, a + ins)
    open(path, "w", encoding="utf-8", newline="").write(s)
    print("%s: %d changes" % (path, len(todo)))


def copy_headers(src_dir):
    fdx = os.path.join(src_dir, "fdx")
    os.makedirs(fdx, exist_ok=True)
    for h in HEADERS:
        s = open(os.path.join(FRONT, h), encoding="utf-8").read()
        s = s.replace("#include <SDL.h>", "#include <SDL2/SDL.h>")
        open(os.path.join(fdx, h), "w", encoding="utf-8", newline="\n").write(s)
    for h in OWN:
        shutil.copyfile(os.path.join(HERE, h), os.path.join(fdx, h))
    for h in MELON:
        d = os.path.join(src_dir, "melonDS", "src", os.path.dirname(h))
        os.makedirs(d, exist_ok=True)
        shutil.copyfile(os.path.join(ROOT, "melonDS", "src", h), os.path.join(src_dir, "melonDS", "src", h))


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    check = "--check" in sys.argv
    p = args[0]
    if p.endswith(".cpp"):
        p = os.path.dirname(os.path.dirname(p))
    src = os.path.join(p, "src")
    main_cpp, input_cpp = os.path.join(src, "sim_main.cpp"), os.path.join(src, "sim_Input.cpp")
    if "FD_StopSceneWorkers();" in open(main_cpp, encoding="utf-8", errors="replace").read():
        if not check:
            copy_headers(src)
            print("%s: already patched; updated FullDex's layouts in fdx/" % src)
        else:
            print("%s: ok (already patched)" % main_cpp)
        return 0
    patch(main_cpp, MAIN_PAIRS, None, check)
    s = open(main_cpp, encoding="utf-8", newline="").read()
    if not check:
        if DECL not in s:
            if s.count(DECL_ANCHOR) != 1:
                sys.exit("%s: no %s" % (main_cpp, DECL_ANCHOR))
            s = s.replace(DECL_ANCHOR, DECL + DECL_ANCHOR)
        if INCLUDE not in s:
            if s.count(INCLUDE_ANCHOR) != 1:
                sys.exit("%s: no %s" % (main_cpp, INCLUDE_ANCHOR.strip()))
            s = s.replace(INCLUDE_ANCHOR, INCLUDE + INCLUDE_ANCHOR)
        open(main_cpp, "w", encoding="utf-8", newline="").write(s)
    patch(input_cpp, INPUT_PAIRS, None, check)
    fs_c = os.path.join(p, "..", "fs", "src", "fs_file.c")
    if os.path.exists(fs_c):
        fs_txt = open(fs_c, encoding="utf-8", errors="replace").read()
        if "FULLDEX_ROMFILE" in fs_txt and "FULLDEX_ROMCACHE" not in fs_txt:
            patch(fs_c, FS_PAIRS, None, check)
    if not check:
        copy_headers(src)
        print("%s: FullDex's layouts in fdx/" % src)
    return 0


if __name__ == "__main__":
    sys.exit(main())

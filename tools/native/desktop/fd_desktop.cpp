/*
 * fd_desktop.cpp -- FullDex's desktop parts of libsim (FULLDEX_DSK_TEST), compiled into libsim.a by
 * tools/native/desktop/build_desktop_ntr_kit.py and called from sim_main.cpp and sim_Input.cpp, which that script
 * patches. Only for the desktop target (FULLDEX_DESKTOP); elsewhere this file is empty.
 *
 * The window: FULLDEX_HIDDEN=1 makes it hidden (no window on screen; OpenGL still draws). In the single-screen layout
 * (FullDex's view) the window is 1280x720, or FULLDEX_WINDOW=WxH. FULLDEX_LAYOUT (single, vertical, horizontal,
 * large) comes before sim_config.ini's layout.
 *
 * The test hooks, the same as upstream's Mac libsim's, so tools/native/desktop/run_headless.py can drive the game. A
 * frame is one SIM_Render (one DS vblank), counted from 1.
 *   FULLDEX_KEYS      "A-B:NAME" holds a DS key from frame A to B (A B X Y L R START SELECT UP DOWN LEFT RIGHT);
 *                     "A-B:Tx.y" touches the touch screen at DS pixel (x, y). Items separated by commas or new lines.
 *   FULLDEX_SHOT      the frames whose composed window is written as shot-NNNNN.ppm: "60,300,900" or "100-900/50"
 *                     (a frame that shows no new picture, fast forward's or a repeated vblank's, is shot at the
 *                     next frame that does, under its own number)
 *   fdquit.txt        in the current folder: the program ends at the next frame (exit status 0)
 *   FULLDEX_SDL_KEYS  "A-B:NAME": real SDL key events, SDL_KEYDOWN at frame A and SDL_KEYUP after frame B, for the
 *                     key SDL names NAME ("X", "Return", "Left Shift", "Up"), through libsim's own keyboard mapping
 *   FULLDEX_SDL_PAD   "A-B:NAME": a virtual game controller (SDL_JoystickAttachVirtualEx) with NAME held, an SDL
 *                     button name (a b x y back guide start leftstick rightstick leftshoulder rightshoulder dpup
 *                     dpdown dpleft dpright) or an axis at its end (righttrigger, lefttrigger, leftx+, leftx-,
 *                     lefty+, lefty-), through FullDex's own controller mapping
 * Each event the hooks make is written to stderr as "[fddsk] ...".
 */
#if defined(FULLDEX_DESKTOP)
#include <nitro/types.h>
#include <nitro/ioreg.h>
#include <nitro/hw/X86/mmap_shared.h>

#include <SDL2/SDL.h>
#include <simulator/sim_opengl.h>
#include <simulator/sim.h>
#include <simulator/config/sim_config.h>

#include "fd_view.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#include <string>
#include <vector>
#include <algorithm>

#if defined(__APPLE__)
#include <pthread.h>
#endif

extern TPData s_tpData;

namespace {

struct Item {
  unsigned from, to;
  std::string name;
  int tx, ty;      // a touch's DS pixel (FULLDEX_KEYS "Tx.y"), else -1
  bool down;       // the event for its start has been made
  bool up;         // the event for its end has been made
};

std::vector<Item> ParseItems(const char *env)
{
  std::vector<Item> out;
  const char *s = getenv(env);
  if (!s) return out;
  std::string all(s);
  for (char &c : all)
    if (c == '\n' || c == ';') c = ',';
  size_t i = 0;
  while (i <= all.size()) {
    size_t j = all.find(',', i);
    if (j == std::string::npos) j = all.size();
    std::string it = all.substr(i, j - i);
    i = j + 1;
    while (!it.empty() && (it[0] == ' ' || it[0] == '\t')) it.erase(0, 1);
    if (it.empty() || it[0] == '#') continue;
    size_t colon = it.find(':');
    if (colon == std::string::npos) continue;
    Item x{};
    unsigned a = 0, b = 0;
    if (sscanf(it.c_str(), "%u-%u", &a, &b) == 2) {
    } else if (sscanf(it.c_str(), "%u", &a) == 1) {
      b = a;
    } else {
      continue;
    }
    x.from = a; x.to = b < a ? a : b;
    x.name = it.substr(colon + 1);
    while (!x.name.empty() && (x.name.back() == ' ' || x.name.back() == '\r')) x.name.pop_back();
    x.tx = x.ty = -1;
    if (x.name.size() > 1 && (x.name[0] == 'T' || x.name[0] == 't') &&
        sscanf(x.name.c_str() + 1, "%d.%d", &x.tx, &x.ty) != 2) {
      x.tx = x.ty = -1;
    }
    out.push_back(x);
  }
  return out;
}

// DS keys as FD_PadBit's bits: 0 A, 1 B, 2 SELECT, 3 START, 4 RIGHT, 5 LEFT, 6 UP, 7 DOWN, 8 R, 9 L, 10 X, 11 Y
int DsBit(const std::string &n)
{
  static const char *names[] = {"A", "B", "SELECT", "START", "RIGHT", "LEFT", "UP", "DOWN", "R", "L", "X", "Y"};
  for (int b = 0; b < 12; b++)
    if (!strcasecmp(n.c_str(), names[b])) return b;
  return -1;
}

unsigned s_frame = 0;
bool s_loaded = false;
std::vector<Item> s_keys, s_sdlKeys, s_pad;
std::vector<unsigned> s_shots;  // sorted, each taken once
size_t s_shotNext = 0;
unsigned s_keysApplied = 0;
bool s_touchApplied = false;
SDL_Joystick *s_padJoy = nullptr;
std::string s_ctlDir;       // FULLDEX_CTL (CtlPoll)
std::string s_ctlPending;     // the commands after a 'wait'
unsigned s_ctlWaitUntil = 0;
bool s_ctlWaiting = false;    // a 'wait' is running (s_ctlPending may be empty)
unsigned s_ctlDone = 0;
std::vector<std::string> s_ctlShots;

void ParseShots()
{
  const char *s = getenv("FULLDEX_SHOT");
  if (!s) return;
  std::string all(s);
  size_t i = 0;
  while (i <= all.size()) {
    size_t j = all.find(',', i);
    if (j == std::string::npos) j = all.size();
    std::string it = all.substr(i, j - i);
    i = j + 1;
    unsigned a = 0, b = 0, step = 0;
    if (sscanf(it.c_str(), "%u-%u/%u", &a, &b, &step) == 3 && step > 0) {
      for (unsigned f = a; f <= b; f += step) s_shots.push_back(f);
    } else if (sscanf(it.c_str(), "%u-%u", &a, &b) == 2) {
      for (unsigned f = a; f <= b; f++) s_shots.push_back(f);
    } else if (sscanf(it.c_str(), "%u", &a) == 1) {
      s_shots.push_back(a);
    }
  }
  std::sort(s_shots.begin(), s_shots.end());
}

void Load()
{
  if (s_loaded) return;
  s_loaded = true;
  s_keys = ParseItems("FULLDEX_KEYS");
  s_sdlKeys = ParseItems("FULLDEX_SDL_KEYS");
  s_pad = ParseItems("FULLDEX_SDL_PAD");
  ParseShots();
  if (const char *c = getenv("FULLDEX_CTL")) s_ctlDir = c;
  fprintf(stderr, "[fddsk] test hooks: %zu keys, %zu SDL keys, %zu pad items, %zu shots\n", s_keys.size(),
          s_sdlKeys.size(), s_pad.size(), s_shots.size());
}

void SetDsKey(int bit, bool down)
{
  const u16 m = (u16)(1u << bit);
  if (bit < 10) {
    s_reg_PAD_KEYINPUT = down ? (u16)(s_reg_PAD_KEYINPUT & ~m) : (u16)(s_reg_PAD_KEYINPUT | m);
  } else {
    *(vu16 *)HW_BUTTON_XY_BUF = down ? (u16)(*(vu16 *)HW_BUTTON_XY_BUF & ~m) : (u16)(*(vu16 *)HW_BUTTON_XY_BUF | m);
  }
  FD_Merged_NoteKey(bit, down ? 1 : 0);
}

void PushKey(const std::string &name, bool down)
{
  SDL_Keycode k = SDL_GetKeyFromName(name.c_str());
  if (k == SDLK_UNKNOWN) {
    fprintf(stderr, "[fddsk] frame %u: no SDL key named '%s'\n", s_frame, name.c_str());
    return;
  }
  SDL_Event e;
  SDL_zero(e);
  e.type = down ? SDL_KEYDOWN : SDL_KEYUP;
  e.key.state = down ? SDL_PRESSED : SDL_RELEASED;
  e.key.timestamp = SDL_GetTicks();
  if (SDL_Window *w = SIM_GetSDLWindow()) e.key.windowID = SDL_GetWindowID(w);
  e.key.keysym.sym = k;
  e.key.keysym.scancode = SDL_GetScancodeFromKey(k);
  const int r = SDL_PushEvent(&e);
  fprintf(stderr, "[fddsk] frame %u: SDL key %s %s (%s)\n", s_frame, name.c_str(), down ? "down" : "up",
          r == 1 ? "pushed" : SDL_GetError());
}

void AttachPad()
{
  if (s_padJoy || s_pad.empty()) return;
  // (The hidden test window never has focus, and SDL drops a controller's presses and moves from rest while the
  // program is in the background. Only the test controller's runs set this; a player's window has focus.)
  SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
  if (!SDL_WasInit(SDL_INIT_JOYSTICK)) SDL_InitSubSystem(SDL_INIT_JOYSTICK);
  SDL_VirtualJoystickDesc d;
  SDL_zero(d);
  d.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
  d.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
  d.naxes = SDL_CONTROLLER_AXIS_MAX;
  d.nbuttons = SDL_CONTROLLER_BUTTON_MAX;
  d.name = "FullDex test controller";
  const int idx = SDL_JoystickAttachVirtualEx(&d);
  if (idx < 0) {
    fprintf(stderr, "[fddsk] virtual controller not attached: %s\n", SDL_GetError());
    s_pad.clear();
    return;
  }
  s_padJoy = SDL_JoystickOpen(idx);
  fprintf(stderr, "[fddsk] virtual controller attached at %d: %s, game controller %s\n", idx,
          s_padJoy ? "open" : SDL_GetError(), SDL_IsGameController(idx) ? "yes" : "no");
  // (the triggers rest at their lowest value; the sticks at the middle)
  if (s_padJoy) {
    SDL_JoystickSetVirtualAxis(s_padJoy, SDL_CONTROLLER_AXIS_TRIGGERLEFT, -32768);
    SDL_JoystickSetVirtualAxis(s_padJoy, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -32768);
  }
}

void SetPad(const std::string &name, bool down)
{
  if (!s_padJoy) return;
  std::string n = name;
  int sign = 0;
  if (!n.empty() && (n.back() == '+' || n.back() == '-')) {
    sign = n.back() == '+' ? 1 : -1;
    n.pop_back();
  }
  const SDL_GameControllerButton b = SDL_GameControllerGetButtonFromString(n.c_str());
  int r = -1;
  if (b != SDL_CONTROLLER_BUTTON_INVALID) {
    r = SDL_JoystickSetVirtualButton(s_padJoy, b, down ? 1 : 0);
  } else {
    const SDL_GameControllerAxis a = SDL_GameControllerGetAxisFromString(n.c_str());
    if (a != SDL_CONTROLLER_AXIS_INVALID) {
      const bool trigger = a == SDL_CONTROLLER_AXIS_TRIGGERLEFT || a == SDL_CONTROLLER_AXIS_TRIGGERRIGHT;
      const Sint16 rest = trigger ? -32768 : 0;
      const Sint16 end = (trigger || sign >= 0) ? 32767 : -32768;
      r = SDL_JoystickSetVirtualAxis(s_padJoy, a, down ? end : rest);
    }
  }
  SDL_GameController *gc = SDL_GameControllerFromInstanceID(SDL_JoystickInstanceID(s_padJoy));
  const SDL_GameControllerAxis ax = SDL_GameControllerGetAxisFromString(n.c_str());
  fprintf(stderr, "[fddsk] frame %u: pad %s %s (%s; before this, the controller read %d)\n", s_frame, name.c_str(),
          down ? "down" : "up", r == 0 ? "set" : "unknown name or failed",
          gc && ax != SDL_CONTROLLER_AXIS_INVALID ? (int)SDL_GameControllerGetAxis(gc, ax) : -1);
}

void ShotNamed(const char *name);

void Shot(unsigned frame)
{
  char name[64];
  snprintf(name, sizeof name, "shot-%05u.ppm", frame);
  ShotNamed(name);
}

void ShotNamed(const char *name)
{
  SDL_Window *w = SIM_GetSDLWindow();
  if (!w) return;
  int dw = 0, dh = 0;
  SDL_GL_GetDrawableSize(w, &dw, &dh);
  if (dw <= 0 || dh <= 0) return;
  std::vector<unsigned char> px((size_t)dw * dh * 3), row((size_t)dw * 3);
  GLint readFb = 0, packAlign = 4;
  glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFb);
  glGetIntegerv(GL_PACK_ALIGNMENT, &packAlign);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
  glReadBuffer(GL_BACK);
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(0, 0, dw, dh, GL_RGB, GL_UNSIGNED_BYTE, px.data());
  glPixelStorei(GL_PACK_ALIGNMENT, packAlign);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)readFb);
  for (int y = 0; y < dh / 2; y++) {  // (OpenGL's rows go up from the bottom)
    unsigned char *a = &px[(size_t)y * dw * 3], *b = &px[(size_t)(dh - 1 - y) * dw * 3];
    memcpy(row.data(), a, row.size()); memcpy(a, b, row.size()); memcpy(b, row.data(), row.size());
  }
  if (FILE *f = fopen(name, "wb")) {
    fprintf(f, "P6\n%d %d\n255\n", dw, dh);
    fwrite(px.data(), 1, px.size(), f);
    fclose(f);
    fprintf(stderr, "[fddsk] frame %u: %s %dx%d\n", s_frame, name, dw, dh);
  }
}

/* FULLDEX_CTL=DIR: a test script drives the running game. DIR/cmd is read and removed once a frame when it is
 * there; one command a line, counted from the frame being made:
 *   key NAME N        hold a DS key (A B X Y L R START SELECT UP DOWN LEFT RIGHT) for N frames
 *   touch X Y N       touch the bottom screen at DS pixel (X, Y) for N frames
 *   sdlkey NAME N     a real SDL key event (SDL's key names: X, Return, Left Shift, Up), down then up N frames later
 *   pad NAME N        the virtual game controller's button or axis (a, b, start, dpup, lefty+, triggerright) for N frames
 *   shot NAME         the window's next picture as DIR/NAME.ppm
 *   wait N            the commands after this line run N frames later
 *   quit              end the program
 * DIR/ack then holds "<command files done> <frame>". Supports key, touch, sdlkey, pad, wait, shot, and quit commands. */

void CtlAck()
{
  std::string p = s_ctlDir + "/ack.tmp", q = s_ctlDir + "/ack";
  if (FILE *f = fopen(p.c_str(), "w")) {
    fprintf(f, "%u %u\n", s_ctlDone, s_frame);
    fclose(f);
    rename(p.c_str(), q.c_str());
  }
}

void CtlRun(const std::string &text, unsigned f)
{
  size_t i = 0;
  while (i < text.size()) {
    size_t j = text.find('\n', i);
    if (j == std::string::npos) j = text.size();
    std::string line = text.substr(i, j - i);
    i = j + 1;
    char a[64] = "", b[64] = "";
    int n = 0, x = 0, y = 0;
    if (sscanf(line.c_str(), "wait %d", &n) == 1) {
      s_ctlPending = text.substr(i);
      s_ctlWaitUntil = f + (unsigned)(n > 0 ? n : 0);
      s_ctlWaiting = true;
      return;
    } else if (sscanf(line.c_str(), "key %63s %d", a, &n) == 2) {
      s_keys.push_back(Item{f, f + (unsigned)(n > 0 ? n - 1 : 0), a, -1, -1, false, false});
    } else if (sscanf(line.c_str(), "touch %d %d %d", &x, &y, &n) == 3) {
      s_keys.push_back(Item{f, f + (unsigned)(n > 0 ? n - 1 : 0), "T", x, y, false, false});
    } else if (sscanf(line.c_str(), "sdlkey %63[^0-9\n] %d", a, &n) == 2 || sscanf(line.c_str(), "sdlkey %63s %d", a, &n) == 2) {
      std::string k(a);
      while (!k.empty() && k.back() == ' ') k.pop_back();
      s_sdlKeys.push_back(Item{f, f + (unsigned)(n > 0 ? n - 1 : 0), k, -1, -1, false, false});
    } else if (sscanf(line.c_str(), "pad %63s %d", a, &n) == 2) {
      s_pad.push_back(Item{f, f + (unsigned)(n > 0 ? n - 1 : 0), a, -1, -1, false, false});
    } else if (sscanf(line.c_str(), "shot %63s", b) == 1) {
      s_ctlShots.push_back(s_ctlDir + "/" + b + ".ppm");
    } else if (!strncmp(line.c_str(), "quit", 4)) {
      fprintf(stderr, "[fddsk] frame %u: quit from %s\n", s_frame, s_ctlDir.c_str());
      fflush(NULL);
      _exit(0);
    }
  }
  s_ctlPending.clear();
}

void CtlPoll(unsigned f)
{
  if (s_ctlDir.empty()) return;
  if (s_ctlWaiting) {
    if (f < s_ctlWaitUntil) return;
    s_ctlWaiting = false;
    std::string t = s_ctlPending;
    CtlRun(t, f);
    if (!s_ctlWaiting) { s_ctlDone++; CtlAck(); }
    return;
  }
  std::string p = s_ctlDir + "/cmd";
  FILE *fp = fopen(p.c_str(), "rb");
  if (!fp) return;
  std::string t;
  char buf[4096];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, fp)) > 0) t.append(buf, n);
  fclose(fp);
  remove(p.c_str());
  CtlRun(t, f);
  if (!s_ctlWaiting) { s_ctlDone++; CtlAck(); }
}

}  // namespace

extern "C" {

/* sim_main.cpp: every SDL_CreateWindow of libsim comes here. */
SDL_Window *FD_DskCreateWindow(const char *title, int x, int y, int w, int h, Uint32 flags)
{
  const char *hidden = getenv("FULLDEX_HIDDEN");
  if (hidden && *hidden && *hidden != '0') flags = (flags & ~(Uint32)SDL_WINDOW_SHOWN) | SDL_WINDOW_HIDDEN;
  SIM_config_type *cfg = SIM_GetConfigPtr();
  int ww = 0, wh = 0;
  const char *size = getenv("FULLDEX_WINDOW");
  if (size && sscanf(size, "%dx%d", &ww, &wh) == 2 && ww > 0 && wh > 0) {
    w = ww; h = wh;
  } else if (cfg && cfg->screenLayout == SIM_CONFIG_SCREEN_LAYOUT_SINGLE && (cfg->windowWidth == 0 || cfg->windowHeight == 0)) {
    w = 1280; h = 720;
  }
  SDL_Window *win = SDL_CreateWindow(title, x, y, w, h, flags);
  fprintf(stderr, "[fddsk] window %dx%d%s: %s\n", w, h, (flags & SDL_WINDOW_HIDDEN) ? " hidden" : "",
          win ? "made" : SDL_GetError());
  return win;
}

/* sim_main.cpp: after sim_config.ini is read. */
void FD_DskConfig(void)
{
  SIM_config_type *cfg = SIM_GetConfigPtr();
  const char *l = getenv("FULLDEX_LAYOUT");
  if (cfg && l && *l) {
    if (!strcmp(l, "single")) cfg->screenLayout = SIM_CONFIG_SCREEN_LAYOUT_SINGLE;
    else if (!strcmp(l, "vertical")) cfg->screenLayout = SIM_CONFIG_SCREEN_LAYOUT_VERTICAL;
    else if (!strcmp(l, "horizontal")) cfg->screenLayout = SIM_CONFIG_SCREEN_LAYOUT_HORIZONTAL;
    else if (!strcmp(l, "large")) cfg->screenLayout = SIM_CONFIG_SCREEN_LAYOUT_LARGE;
  }
  if (cfg) fprintf(stderr, "[fddsk] layout %d (3 is FullDex's single-screen view), internal resolution %dx\n",
                   (int)cfg->screenLayout, (int)cfg->internalResolutionScale);
}

/* sim_Input.cpp's Process, at its end: the scripted keys and touches over what the player's input set. */
void FD_DskAfterInput(void)
{
  Load();
  const unsigned f = s_frame + 1;  // (the frame being made)
  CtlPoll(f);
  unsigned want = 0;
  int touchX = -1, touchY = -1;
  for (const Item &x : s_keys) {
    if (f < x.from || f > x.to) continue;
    if (x.tx >= 0) { touchX = x.tx; touchY = x.ty; continue; }
    const int b = DsBit(x.name);
    if (b >= 0) want |= 1u << b;
  }
  const unsigned diff = want ^ s_keysApplied;
  for (int b = 0; b < 12; b++)
    if ((diff >> b) & 1u) SetDsKey(b, (want >> b) & 1u);
  s_keysApplied = want;
  if (touchX >= 0) {
    s_tpData.x = (u16)touchX;
    s_tpData.y = (u16)touchY;
    s_tpData.touch = 1;
    s_tpData.validity = 0;
    s_touchApplied = true;
  } else if (s_touchApplied) {
    s_tpData.touch = 0;
    s_tpData.validity = 0;
    s_touchApplied = false;
  }
  for (Item &x : s_sdlKeys) {
    if (!x.down && f >= x.from) { x.down = true; PushKey(x.name, true); }
    if (x.down && !x.up && f > x.to) { x.up = true; PushKey(x.name, false); }
  }
  if (!s_pad.empty()) {
    AttachPad();
    for (Item &x : s_pad) {
      if (!x.down && f >= x.from) { x.down = true; SetPad(x.name, true); }
      if (x.down && !x.up && f > x.to) { x.up = true; SetPad(x.name, false); }
    }
  }
}

/* sim_main.cpp's SIM_Render, before the window's buffers are swapped: drawn is 0 when this vblank makes no new
 * picture (the swap is left out). The frame count, the shots and fdquit.txt. */
extern "C++" { namespace SIM { extern const char *G3VertexShader, *G3FragmentShader, *G2VertexShader, *G2FragmentShader; } }

/* Once, with the window's GL context current: GL's version and renderer, and whether libsim's shaders compile
 * here (libsim does not report a failed compile; a 3D layer that stays black is the sign). */
static void GlCheck(void)
{
  fprintf(stderr, "[fddsk] GL %s, GLSL %s, %s\n", (const char *)glGetString(GL_VERSION),
          (const char *)glGetString(GL_SHADING_LANGUAGE_VERSION), (const char *)glGetString(GL_RENDERER));
  struct { const char *name, *src; GLenum type; } sh[] = {
    {"g3 vertex", SIM::G3VertexShader, GL_VERTEX_SHADER}, {"g3 fragment", SIM::G3FragmentShader, GL_FRAGMENT_SHADER},
    {"g2 vertex", SIM::G2VertexShader, GL_VERTEX_SHADER}, {"g2 fragment", SIM::G2FragmentShader, GL_FRAGMENT_SHADER}};
  for (auto &x : sh) {
    GLuint id = glCreateShader(x.type);
    glShaderSource(id, 1, &x.src, NULL);
    glCompileShader(id);
    GLint ok = 0; char log[1024] = "";
    glGetShaderiv(id, GL_COMPILE_STATUS, &ok);
    if (!ok) glGetShaderInfoLog(id, sizeof log, NULL, log);
    fprintf(stderr, "[fddsk] shader %s: %s %s\n", x.name, ok ? "compiles" : "FAILS", log);
    glDeleteShader(id);
  }
  fprintf(stderr, "[fddsk] glGetError 0x%x\n", glGetError());
}

/* FULLDEX_WATCHLOG=name (test only): a line every 60 vblanks with, per vblank, 1 when the game entered that watched
 * function in it (the view's function watch, hgss_watch.py) and 0 when not. */
extern "C" unsigned g_fdWatchFrame __attribute__((weak));
extern "C" unsigned g_fdWatchLast[] __attribute__((weak));
extern "C" const unsigned g_fdWatchCount __attribute__((weak));
extern "C" const char *const g_fdWatchNames[] __attribute__((weak));
static void WatchLog(void)
{
  static int s_id = -2;
  static std::string s_line;
  if (s_id == -2) {
    s_id = -1;
    const char *want = getenv("FULLDEX_WATCHLOG");
    if (want && &g_fdWatchCount && g_fdWatchNames && g_fdWatchLast)
      for (unsigned i = 0; i < g_fdWatchCount && g_fdWatchNames[i]; i++)
        if (!strcmp(g_fdWatchNames[i], want)) s_id = (int)i;
    if (want) fprintf(stderr, "[fddsk] watch log: %s is %d\n", want, s_id);
  }
  if (s_id < 0) return;
  s_line += g_fdWatchLast[s_id] + 1 == g_fdWatchFrame ? '1' : '0';
  if (s_line.size() >= 60) {
    fprintf(stderr, "[fddsk] frame %u watch %s\n", s_frame, s_line.c_str());
    s_line.clear();
  }
}

void FD_DskBeforeSwap(int drawn)
{
  Load();
  if (s_frame == 0) GlCheck();
  WatchLog();
  if (getenv("FULLDEX_GLERR") && (s_frame % 60) == 0) {
    GLenum e = glGetError();
    if (e) fprintf(stderr, "[fddsk] frame %u: glGetError 0x%x\n", s_frame, e);
  }
  s_frame++;
  if (drawn) {
    bool took = false;
    while (s_shotNext < s_shots.size() && s_shots[s_shotNext] <= s_frame) {
      if (!took) Shot(s_shots[s_shotNext]);
      took = true;
      s_shotNext++;
    }
    for (const std::string &n : s_ctlShots) ShotNamed(n.c_str());
    s_ctlShots.clear();
  }
  if (s_frame % 15 == 0 && access("fdquit.txt", F_OK) == 0) {
    fprintf(stderr, "[fddsk] frame %u: fdquit.txt, ending\n", s_frame);
    fflush(NULL);
    _exit(0);
  }
}

unsigned FD_DskFrame(void) { return s_frame; }

#if defined(__APPLE__)
/* sim_Input.cpp, sim_gui_pad.cpp: libsim polls events in SIM_Render, which runs in whichever game thread waits for
 * the vblank. Off the main thread, macOS's event pump stops the program (nextEventMatchingMask should only be called
 * from the Main Thread); there the events already in SDL's queue are taken without pumping. */
int FD_DskPollEvent(SDL_Event *e)
{
  if (pthread_main_np()) return SDL_PollEvent(e);
  return SDL_PeepEvents(e, 1, e ? SDL_GETEVENT : SDL_PEEKEVENT, SDL_FIRSTEVENT, SDL_LASTEVENT) > 0;
}
#endif

}  // extern "C"
#endif  // FULLDEX_DESKTOP

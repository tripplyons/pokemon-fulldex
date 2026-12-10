/* rpm_ctl.c -- drive a running native game from a command file, for test runs with no window on screen.
 *
 * Off unless RPM_CTL names a file. The program reads the lines appended to that file while it runs and does them
 * one after another, counted in presented frames (calls of SDL_GL_SwapWindow, see rpm_hidden.c):
 *
 *   key NAME N      hold a DS button for N frames, then wait 4 frames. NAME: A B X Y L R START SELECT UP DOWN
 *                   LEFT RIGHT, sent as the key of the kit's default keyboard map (sim_config.ini [PAD]).
 *                   Several names joined with + are held together (key B+UP 30).
 *   touch X Y N     touch the bottom screen at DS pixel X,Y for N frames (the Wide=0 window, 512x768: the bottom
 *                   screen at 2x below the top one), then wait 4 frames.
 *   pad NAME N      hold a button of a virtual game controller for N frames, then wait 4 frames. NAME: A B X Y
 *                   SELECT START L R, numbered as the SDL game controller buttons that sim_config.ini [PAD]
 *                   *JoyKey names (A=0 B=1 X=2 Y=3 SELECT=4 START=6 L=9 R=10). The first pad command attaches
 *                   the controller with SDL_JoystickAttachVirtualEx and opens it; libsim then reads it as it
 *                   reads a real one (SDL_GameControllerGetButton).
 *   wait N          wait N frames.
 *   shot PATH       write the next frame to PATH as a binary PPM.
 *
 * After each command the program appends "done LINE frame F" to RPM_CTL.log. Keys go in as SDL key events
 * (SDL_PushEvent), the way libsim's input loop reads the keyboard. The touch goes in through SDL_GetMouseState,
 * which build_rp_mac.py renames in libsim's sim_Input.cpp.o to rpm_SDL_GetMouseState, and mouse button events.
 */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void glReadPixels(int x, int y, int w, int h, unsigned fmt, unsigned type, void *p);
extern void glPixelStorei(unsigned pname, int param);
extern void glReadBuffer(unsigned mode);
extern void glBindFramebuffer(unsigned target, unsigned fb);

static const char *rpm_ctl_path;
static long rpm_ctl_off;
static unsigned rpm_ctl_frame_no;
static unsigned rpm_ctl_busy_until;
static unsigned rpm_ctl_release_at;
static SDL_Keycode rpm_ctl_held[8];
static int rpm_ctl_nheld;
static int rpm_ctl_touch_x = -1, rpm_ctl_touch_y = -1;
static char rpm_ctl_shot[1024];
static char rpm_ctl_line[1200];
static int rpm_ctl_line_pending;
static SDL_Window *rpm_ctl_window;
static SDL_Joystick *rpm_ctl_pad;
static int rpm_ctl_pad_held = -1;

void rpm_ctl_set_window(SDL_Window *w)
{
    rpm_ctl_window = w;
}

static SDL_Keycode rpm_ctl_key(const char *n)
{
    static const struct { const char *n; SDL_Keycode k; } map[] = {
        {"A", SDLK_z}, {"B", SDLK_x}, {"X", SDLK_c}, {"Y", SDLK_v}, {"L", SDLK_q}, {"R", SDLK_e},
        {"START", SDLK_RETURN}, {"SELECT", SDLK_RSHIFT}, {"UP", SDLK_UP}, {"DOWN", SDLK_DOWN},
        {"LEFT", SDLK_LEFT}, {"RIGHT", SDLK_RIGHT}, {"TAB", SDLK_TAB}, {"SPACE", SDLK_SPACE}};
    for (size_t i = 0; i < sizeof map / sizeof map[0]; i++)
        if (strcmp(n, map[i].n) == 0)
            return map[i].k;
    return 0;
}

static void rpm_ctl_send_key(SDL_Keycode k, int down)
{
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    e.key.state = down ? SDL_PRESSED : SDL_RELEASED;
    e.key.windowID = rpm_ctl_window ? SDL_GetWindowID(rpm_ctl_window) : 0;
    e.key.keysym.sym = k;
    e.key.keysym.scancode = SDL_GetScancodeFromKey(k);
    SDL_PushEvent(&e);
}

static int rpm_ctl_pad_button(const char *n)
{
    static const struct { const char *n; int b; } map[] = {
        {"A", 0}, {"B", 1}, {"X", 2}, {"Y", 3}, {"SELECT", 4}, {"START", 6}, {"L", 9}, {"R", 10}};
    for (size_t i = 0; i < sizeof map / sizeof map[0]; i++)
        if (strcmp(n, map[i].n) == 0)
            return map[i].b;
    return -1;
}

/* a virtual controller with the 15 SDL game controller buttons and 6 axes, opened once */
static SDL_Joystick *rpm_ctl_pad_open(void)
{
    if (rpm_ctl_pad)
        return rpm_ctl_pad;
    /* SDL drops joystick presses while no window has focus, and the hidden test window never has it */
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_InitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER);
    SDL_VirtualJoystickDesc d;
    memset(&d, 0, sizeof d);
    d.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
    d.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
    d.naxes = 6;
    d.nbuttons = 15;
    d.button_mask = 0x7FFF;
    d.axis_mask = 0x3F;
    d.name = "rpm_ctl virtual pad";
    int i = SDL_JoystickAttachVirtualEx(&d);
    if (i >= 0)
        rpm_ctl_pad = SDL_JoystickOpen(i);
    FILE *f = 0;
    char p[1100];
    snprintf(p, sizeof p, "%s.log", rpm_ctl_path);
    if ((f = fopen(p, "a"))) {
        fprintf(f, "pad index %d open %p gamecontroller %d joysticks %d %s\n", i, (void *)rpm_ctl_pad,
                i >= 0 ? SDL_IsGameController(i) : -1, SDL_NumJoysticks(), i < 0 ? SDL_GetError() : "");
        fclose(f);
    }
    return rpm_ctl_pad;
}

static void rpm_ctl_send_button(int down)
{
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
    e.button.windowID = rpm_ctl_window ? SDL_GetWindowID(rpm_ctl_window) : 0;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.state = down ? SDL_PRESSED : SDL_RELEASED;
    e.button.clicks = 1;
    e.button.x = rpm_ctl_touch_x;
    e.button.y = rpm_ctl_touch_y;
    SDL_PushEvent(&e);
}

Uint32 rpm_SDL_GetMouseState(int *x, int *y)
{
    if (rpm_ctl_touch_x >= 0) {
        if (x)
            *x = rpm_ctl_touch_x;
        if (y)
            *y = rpm_ctl_touch_y;
        return SDL_BUTTON(SDL_BUTTON_LEFT);
    }
    return SDL_GetMouseState(x, y);
}

static void rpm_ctl_log(const char *line)
{
    char p[1100];
    snprintf(p, sizeof p, "%s.log", rpm_ctl_path);
    FILE *f = fopen(p, "a");
    if (f) {
        fprintf(f, "done %s frame %u\n", line, rpm_ctl_frame_no);
        fclose(f);
    }
}

/* the next whole line of the command file, or 0 */
static int rpm_ctl_next(char *out, size_t n)
{
    FILE *f = fopen(rpm_ctl_path, "r");
    if (!f)
        return 0;
    int got = 0;
    if (fseek(f, rpm_ctl_off, SEEK_SET) == 0 && fgets(out, (int)n, f)) {
        size_t len = strlen(out);
        if (len && out[len - 1] == '\n') {
            rpm_ctl_off += (long)len;
            out[len - 1] = 0;
            got = 1;
        }
    }
    fclose(f);
    return got;
}

static void rpm_ctl_write_shot(SDL_Window *w)
{
    int dw = 0, dh = 0;
    SDL_GL_GetDrawableSize(w, &dw, &dh);
    if (dw <= 0 || dh <= 0)
        return;
    unsigned char *px = malloc((size_t)dw * dh * 3);
    if (!px)
        return;
    glBindFramebuffer(0x8CA8 /* GL_READ_FRAMEBUFFER */, 0);
    glReadBuffer(0x0405 /* GL_BACK */);
    glPixelStorei(0x0D05 /* GL_PACK_ALIGNMENT */, 1);
    glReadPixels(0, 0, dw, dh, 0x1907 /* GL_RGB */, 0x1401 /* GL_UNSIGNED_BYTE */, px);
    FILE *f = fopen(rpm_ctl_shot, "wb");
    if (f) {
        fprintf(f, "P6 %d %d 255\n", dw, dh);
        for (int y = dh - 1; y >= 0; y--)
            fwrite(px + (size_t)y * dw * 3, 1, (size_t)dw * 3, f);
        fclose(f);
    }
    free(px);
}

/* called once a frame, before the present, with the GL context current */
void rpm_ctl_frame(SDL_Window *w)
{
    if (!rpm_ctl_path) {
        static int checked;
        if (checked)
            return;
        checked = 1;
        rpm_ctl_path = getenv("RPM_CTL");
        if (!rpm_ctl_path || !*rpm_ctl_path) {
            rpm_ctl_path = 0;
            return;
        }
    }
    rpm_ctl_frame_no++;
    /* libsim polls events off the main thread without a pump (rpm_hidden.c), so nothing else moves the virtual
       controller's state into SDL's joystick events */
    if (rpm_ctl_pad)
        SDL_JoystickUpdate();
    if (rpm_ctl_shot[0]) {
        rpm_ctl_write_shot(w);
        rpm_ctl_shot[0] = 0;
        rpm_ctl_log(rpm_ctl_line);
        rpm_ctl_line_pending = 0;
    }
    if (rpm_ctl_release_at && rpm_ctl_frame_no >= rpm_ctl_release_at) {
        for (int i = 0; i < rpm_ctl_nheld; i++)
            rpm_ctl_send_key(rpm_ctl_held[i], 0);
        rpm_ctl_nheld = 0;
        if (rpm_ctl_pad_held >= 0 && rpm_ctl_pad) {
            SDL_JoystickSetVirtualButton(rpm_ctl_pad, rpm_ctl_pad_held, 0);
            rpm_ctl_pad_held = -1;
        }
        if (rpm_ctl_touch_x >= 0) {
            rpm_ctl_send_button(0);
            rpm_ctl_touch_x = rpm_ctl_touch_y = -1;
        }
        rpm_ctl_release_at = 0;
    }
    if (rpm_ctl_frame_no < rpm_ctl_busy_until || rpm_ctl_shot[0])
        return;
    if (rpm_ctl_line_pending) {
        rpm_ctl_log(rpm_ctl_line);
        rpm_ctl_line_pending = 0;
    }
    if (!rpm_ctl_next(rpm_ctl_line, sizeof rpm_ctl_line))
        return;
    char a[32] = "", arg1[1024] = "", b[64] = "", c[64] = "";
    int n = sscanf(rpm_ctl_line, "%31s %1023s %63s %63s", a, arg1, b, c);
    rpm_ctl_line_pending = 1;
    if (strcmp(a, "key") == 0 && n >= 2) {
        int frames = n >= 3 ? atoi(b) : 6;
        char names[192];
        snprintf(names, sizeof names, "%s", arg1);
        rpm_ctl_nheld = 0;
        for (char *t = strtok(names, "+"); t && rpm_ctl_nheld < 8; t = strtok(0, "+")) {
            SDL_Keycode k = rpm_ctl_key(t);
            if (k) {
                rpm_ctl_held[rpm_ctl_nheld++] = k;
                rpm_ctl_send_key(k, 1);
            }
        }
        rpm_ctl_release_at = rpm_ctl_frame_no + (unsigned)(frames > 0 ? frames : 1);
        rpm_ctl_busy_until = rpm_ctl_release_at + 4;
    } else if (strcmp(a, "touch") == 0 && n >= 3) {
        int frames = n >= 4 ? atoi(c) : 8;
        rpm_ctl_touch_x = atoi(arg1) * 2 + 1;
        rpm_ctl_touch_y = 384 + atoi(b) * 2 + 1;
        rpm_ctl_send_button(1);
        rpm_ctl_release_at = rpm_ctl_frame_no + (unsigned)(frames > 0 ? frames : 1);
        rpm_ctl_busy_until = rpm_ctl_release_at + 4;
    } else if (strcmp(a, "pad") == 0 && n >= 2) {
        int frames = n >= 3 ? atoi(b) : 6;
        int btn = rpm_ctl_pad_button(arg1);
        if (btn >= 0 && rpm_ctl_pad_open()) {
            SDL_JoystickSetVirtualButton(rpm_ctl_pad, btn, 1);
            rpm_ctl_pad_held = btn;
        }
        rpm_ctl_release_at = rpm_ctl_frame_no + (unsigned)(frames > 0 ? frames : 1);
        rpm_ctl_busy_until = rpm_ctl_release_at + 4;
    } else if (strcmp(a, "wait") == 0 && n >= 2) {
        rpm_ctl_busy_until = rpm_ctl_frame_no + (unsigned)atoi(arg1);
    } else if (strcmp(a, "shot") == 0 && n >= 2) {
        /* the path may hold no spaces */
        snprintf(rpm_ctl_shot, sizeof rpm_ctl_shot, "%s", arg1);
    }
}

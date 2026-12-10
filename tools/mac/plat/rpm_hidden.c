/* rpm_hidden.c -- a window that is not shown, for test runs of the native game with no window on screen.
 *
 * build_rp_mac.py renames libsim's call to SDL_CreateWindow (in sim_main.cpp.o) to rpm_SDL_CreateWindow and links
 * this file. With FULLDEX_HIDDEN set to a value other than "0", the window is made with SDL_WINDOW_HIDDEN instead of
 * SDL_WINDOW_SHOWN; without it, the call is SDL_CreateWindow's, unchanged.
 *
 * The same for SDL_GL_SwapWindow (renamed to rpm_SDL_GL_SwapWindow): presenting a window that was never shown blocks
 * in Metal's command submission on this Mac (the first swap in SIM_RenderInit did not return in 10 s), so with
 * FULLDEX_HIDDEN the frame is only flushed (glFlush). FULLDEX_SHOT reads the back buffer before the swap, so the
 * screenshots do not need the present.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct SDL_Window SDL_Window;
extern SDL_Window *SDL_CreateWindow(const char *title, int x, int y, int w, int h, uint32_t flags);

#define RPM_SHOWN 0x4u
#define RPM_HIDDEN 0x8u

static int rpm_hidden(void)
{
    static int v = -1;
    if (v < 0) {
        const char *e = getenv("FULLDEX_HIDDEN");
        v = e && *e && strcmp(e, "0") != 0;
    }
    return v;
}

extern void SDL_GL_SwapWindow(SDL_Window *w);
extern void glFlush(void);

extern void rpm_ctl_frame(SDL_Window *w);
extern void rpm_ctl_set_window(SDL_Window *w);

/* A stop a test run can ask for: DIR/fdquit.txt or SIGTERM/SIGINT.
 *
 * libsim 1.9.1 (Mac) ends cleanly only from its ImGui menu: that sets g_fdQuitReq, and SIM_Render then stops the
 * sound alarms, joins the game threads, calls SDL_Quit and exit(0), logging each step to fdquit.txt. Its event loop
 * (sim_Input.cpp) handles a window close (exit(0) at once) but not SDL_QUIT, which is what SDL makes of SIGTERM and
 * SIGINT, and nothing reads fdquit.txt; so a hidden game stopped only with SIGKILL. Here, once a frame before the
 * present: a SIGTERM or SIGINT (our handler, installed at the first frame over SDL's), or a fdquit.txt in the working
 * directory that is new or changed since the start (libsim's own quit log leaves one behind), sets g_fdQuitReq, and
 * libsim's quit runs. The game saves only when the player saves; its save file is not touched by the quit. */
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>
extern int g_fdQuitReq;
static volatile sig_atomic_t rpm_quit_sig;

static void rpm_quit_on_signal(int sig)
{
    rpm_quit_sig = sig;
}

static void rpm_quit_poll(void)
{
    static int started, asked;
    static struct stat first;
    static int had_first;
    static unsigned n;
    struct stat st;
    if (asked)
        return;
    if (!started) {
        started = 1;
        struct sigaction sa;
        memset(&sa, 0, sizeof sa);
        sa.sa_handler = rpm_quit_on_signal;
        sigemptyset(&sa.sa_mask);
        sigaction(SIGTERM, &sa, 0);
        sigaction(SIGINT, &sa, 0);
        had_first = stat("fdquit.txt", &first) == 0;
    }
    int why = 0;
    if (rpm_quit_sig)
        why = rpm_quit_sig;
    else if ((n++ % 15) == 0 && stat("fdquit.txt", &st) == 0 &&
             (!had_first || st.st_size != first.st_size || st.st_mtimespec.tv_sec != first.st_mtimespec.tv_sec ||
              st.st_mtimespec.tv_nsec != first.st_mtimespec.tv_nsec || st.st_ino != first.st_ino))
        why = -1;
    if (why) {
        asked = 1;
        fprintf(stderr, "rpm: quit asked (%s)\n", why < 0 ? "fdquit.txt" : why == SIGTERM ? "SIGTERM" : "SIGINT");
        g_fdQuitReq = 1;
    }
}

void rpm_SDL_GL_SwapWindow(SDL_Window *w)
{
    rpm_quit_poll();
    rpm_ctl_frame(w); /* rpm_ctl.c: RPM_CTL commands and screenshots */
    if (rpm_hidden())
        glFlush();
    else
        SDL_GL_SwapWindow(w);
}

SDL_Window *rpm_SDL_CreateWindow(const char *title, int x, int y, int w, int h, uint32_t flags)
{
    if (rpm_hidden())
        flags = (flags & ~RPM_SHOWN) | RPM_HIDDEN;
    SDL_Window *win = SDL_CreateWindow(title, x, y, w, h, flags);
    rpm_ctl_set_window(win);
    return win;
}

/* SDL_SetWindowIcon (renamed in libSDL2's SDL_dynapi.c.o to rpm_real_SDL_SetWindowIcon): the game sets the Dock
 * icon at start; with FULLDEX_HIDDEN the main thread waited in NSDockTile's display for the window server, so the
 * icon is not set. */
typedef struct SDL_Surface SDL_Surface;
extern void rpm_real_SDL_SetWindowIcon(SDL_Window *w, SDL_Surface *icon);

void SDL_SetWindowIcon(SDL_Window *w, SDL_Surface *icon)
{
    if (!rpm_hidden())
        rpm_real_SDL_SetWindowIcon(w, icon);
}

/* SDL_PollEvent (renamed in libsim's sim_Input.cpp.o and sim_gui_pad.cpp.o to rpm_SDL_PollEvent): libsim polls
 * events in SIM_Render, which runs in whichever game thread waits for the vertical blank. Off the main thread,
 * SDL's Cocoa event pump throws "nextEventMatchingMask should only be called from the Main Thread" (SIGABRT). There
 * the events already queued are taken without a pump. Found first by the Sacred Gold Mac worker (tools/mac/hgss). */
#include <pthread.h>
typedef union SDL_Event SDL_Event;
extern int SDL_PollEvent(SDL_Event *e);
extern int SDL_PeepEvents(SDL_Event *e, int n, int action, uint32_t lo, uint32_t hi);

int rpm_SDL_PollEvent(SDL_Event *e)
{
    int r;
    if (pthread_main_np())
        r = SDL_PollEvent(e);
    else
        r = SDL_PeepEvents(e, 1, e ? 2 : 1, 0, 0xFFFF) > 0; /* SDL_GETEVENT, or SDL_PEEKEVENT for a NULL event */
    /* RPM_EVLOG=1: print the joystick and controller events libsim takes (types 0x600 to 0x6ff) */
    static int evlog = -1;
    if (evlog < 0)
        evlog = getenv("RPM_EVLOG") != 0;
    if (r && e && evlog) {
        uint32_t t = *(uint32_t *)e;
        if (t >= 0x600 && t < 0x700)
            fprintf(stderr, "rpm ev 0x%x which %d b %d v %d main %d\n", t, ((int32_t *)e)[2],
                    ((uint8_t *)e)[12], ((uint8_t *)e)[13], pthread_main_np());
    }
    return r;
}

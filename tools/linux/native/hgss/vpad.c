/* vpad.c -- a virtual game controller for headless tests of the native game on Linux: an uinput device that looks
 * like an Xbox 360 pad (USB 045e:028e, which SDL's controller database maps), pressed by commands on a FIFO.
 *
 *     vpad FIFO          creates the pad, prints "vpad /dev/input/eventN" and serves FIFO until killed
 *     echo "A 200" > FIFO        holds A for 200 ms (A B X Y L R START SELECT UP DOWN LEFT RIGHT)
 *
 * The pad needs /dev/uinput (docker run --privileged). With no udev in the container, the new event node is made
 * by the caller from /sys/class/input/eventN/dev (sg_play.py does this) before the game starts.
 * Build: zig cc -target aarch64-linux-musl -static -O2 vpad.c -o vpad (or x86_64-linux-musl).
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/uinput.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static int fd;

static void emit(int type, int code, int value)
{
    struct input_event e;
    memset(&e, 0, sizeof e);
    e.type = type; e.code = code; e.value = value;
    if (write(fd, &e, sizeof e) != sizeof e)
        perror("vpad: write");
}

static void sync_ev(void) { emit(EV_SYN, SYN_REPORT, 0); }

static void msleep(int ms)
{
    struct timespec t = { ms / 1000, (ms % 1000) * 1000000L };
    nanosleep(&t, NULL);
}

static const struct { const char *name; int code; } BUTTONS[] = {
    { "A", BTN_SOUTH }, { "B", BTN_EAST }, { "X", BTN_NORTH }, { "Y", BTN_WEST }, { "L", BTN_TL }, { "R", BTN_TR },
    { "SELECT", BTN_SELECT }, { "START", BTN_START },
};

static void press(const char *name, int ms)
{
    int hat = -1, dir = 0;
    if (!strcmp(name, "UP")) { hat = ABS_HAT0Y; dir = -1; }
    else if (!strcmp(name, "DOWN")) { hat = ABS_HAT0Y; dir = 1; }
    else if (!strcmp(name, "LEFT")) { hat = ABS_HAT0X; dir = -1; }
    else if (!strcmp(name, "RIGHT")) { hat = ABS_HAT0X; dir = 1; }
    if (hat >= 0) {
        emit(EV_ABS, hat, dir); sync_ev(); msleep(ms); emit(EV_ABS, hat, 0); sync_ev();
        return;
    }
    for (size_t i = 0; i < sizeof BUTTONS / sizeof BUTTONS[0]; i++)
        if (!strcmp(name, BUTTONS[i].name)) {
            emit(EV_KEY, BUTTONS[i].code, 1); sync_ev(); msleep(ms); emit(EV_KEY, BUTTONS[i].code, 0); sync_ev();
            return;
        }
    fprintf(stderr, "vpad: no button %s\n", name);
}

static void absinfo(int code, int min, int max)
{
    struct uinput_abs_setup a;
    memset(&a, 0, sizeof a);
    a.code = code; a.absinfo.minimum = min; a.absinfo.maximum = max;
    if (ioctl(fd, UI_ABS_SETUP, &a) < 0)
        perror("vpad: UI_ABS_SETUP");
    ioctl(fd, UI_SET_ABSBIT, code);
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: vpad FIFO\n");
        return 2;
    }
    fd = open("/dev/uinput", O_WRONLY | O_NONBLOCK);
    if (fd < 0) {
        perror("vpad: /dev/uinput");
        return 1;
    }
    /* the xpad driver's button set, in its order: SDL numbers the buttons by code, b0..b10 as its mapping expects */
    static const int keys[] = { BTN_SOUTH, BTN_EAST, BTN_NORTH, BTN_WEST, BTN_TL, BTN_TR, BTN_SELECT, BTN_START,
                                BTN_MODE, BTN_THUMBL, BTN_THUMBR };
    ioctl(fd, UI_SET_EVBIT, EV_KEY);
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++)
        ioctl(fd, UI_SET_KEYBIT, keys[i]);
    ioctl(fd, UI_SET_EVBIT, EV_ABS);
    absinfo(ABS_X, -32768, 32767); absinfo(ABS_Y, -32768, 32767); absinfo(ABS_Z, 0, 255);
    absinfo(ABS_RX, -32768, 32767); absinfo(ABS_RY, -32768, 32767); absinfo(ABS_RZ, 0, 255);
    absinfo(ABS_HAT0X, -1, 1); absinfo(ABS_HAT0Y, -1, 1);
    struct uinput_setup u;
    memset(&u, 0, sizeof u);
    u.id.bustype = BUS_USB; u.id.vendor = 0x045e; u.id.product = 0x028e; u.id.version = 0x0110;
    strcpy(u.name, "Microsoft X-Box 360 pad");
    if (ioctl(fd, UI_DEV_SETUP, &u) < 0 || ioctl(fd, UI_DEV_CREATE) < 0) {
        perror("vpad: UI_DEV_CREATE");
        return 1;
    }
    char sys[64] = "";
    if (ioctl(fd, UI_GET_SYSNAME(sizeof sys), sys) >= 0) {
        char path[160];
        snprintf(path, sizeof path, "/sys/devices/virtual/input/%s", sys);
        DIR *d = opendir(path);
        struct dirent *e;
        while (d && (e = readdir(d)))
            if (!strncmp(e->d_name, "event", 5))
                printf("vpad /dev/input/%s\n", e->d_name);
        if (d)
            closedir(d);
    }
    fflush(stdout);
    if (mkfifo(argv[1], 0666) < 0 && errno != EEXIST) {
        perror("vpad: mkfifo");
        return 1;
    }
    FILE *f = fopen(argv[1], "r+");   /* r+: the FIFO stays open between writers */
    if (!f) {
        perror("vpad: fifo");
        return 1;
    }
    char line[128], name[32];
    int ms;
    while (fgets(line, sizeof line, f))
        if (sscanf(line, "%31s %d", name, &ms) == 2)
            press(name, ms);
    return 0;
}

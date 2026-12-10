#!/usr/bin/env python3
"""virtual_pad.py -- a virtual Xbox 360 pad through /dev/uinput, for the controller check of a headless game.

Run it in a Linux container that was given the device (docker run --device /dev/uinput ...). It creates the pad,
prints its event node (for example 'pad: event7 13:71'), waits, then plays the steps given as arguments, then
removes the pad:

    virtual_pad.py [--wait SECS] STEP...      STEP is BUTTON:SECS (held), or wait:SECS
    BUTTON: a b x y lb rb back start guide up down left right (the d-pad is hat 0, as the xpad driver reports it)

The pad has the vendor, product, version and button order of the kernel's xpad driver for an Xbox 360 pad, so SDL
applies its built-in mapping (030000005e0400008e02000014010000) and the game sees a GameController. The game's
container sees the pad only if it has a device node for it: make one there with mknod from /sys/class/input.
"""
import fcntl, os, struct, sys, time

EV_SYN, EV_KEY, EV_ABS = 0, 1, 3
UI_SET_EVBIT, UI_SET_KEYBIT, UI_SET_ABSBIT = 0x40045564, 0x40045565, 0x40045567
UI_DEV_CREATE, UI_DEV_DESTROY = 0x5501, 0x5502
BUTTONS = {"a": 0x130, "b": 0x131, "x": 0x133, "y": 0x134, "lb": 0x136, "rb": 0x137,
           "back": 0x13a, "start": 0x13b, "guide": 0x13c, "ls": 0x13d, "rs": 0x13e}
HAT = {"up": (0x11, -1), "down": (0x11, 1), "left": (0x10, -1), "right": (0x10, 1)}
AXES = {0x00: (-32768, 32767), 0x01: (-32768, 32767), 0x02: (0, 255),            # left stick, left trigger
        0x03: (-32768, 32767), 0x04: (-32768, 32767), 0x05: (0, 255),            # right stick, right trigger
        0x10: (-1, 1), 0x11: (-1, 1)}                                             # d-pad (hat 0)


def emit(fd, typ, code, value):
    t = time.time()
    os.write(fd, struct.pack("llHHi", int(t), int((t % 1) * 1e6), typ, code, value))


def main(argv):
    wait = 5.0
    if argv[:1] == ["--wait"]:
        wait = float(argv[1]); argv = argv[2:]
    fd = os.open("/dev/uinput", os.O_WRONLY | os.O_NONBLOCK)
    fcntl.ioctl(fd, UI_SET_EVBIT, EV_KEY)
    fcntl.ioctl(fd, UI_SET_EVBIT, EV_ABS)
    for code in BUTTONS.values():
        fcntl.ioctl(fd, UI_SET_KEYBIT, code)
    absmax, absmin = [0] * 64, [0] * 64
    for code, (lo, hi) in AXES.items():
        fcntl.ioctl(fd, UI_SET_ABSBIT, code)
        absmin[code], absmax[code] = lo, hi
    # struct uinput_user_dev: name[80], input_id (bustype, vendor, product, version), ff_effects_max,
    # absmax[64], absmin[64], absfuzz[64], absflat[64]
    dev = struct.pack("80sHHHHI64i64i64i64i", b"Microsoft X-Box 360 pad", 0x03, 0x045e, 0x028e, 0x0114, 0,
                      *absmax, *absmin, *([0] * 64), *([0] * 64))
    os.write(fd, dev)
    fcntl.ioctl(fd, UI_DEV_CREATE)
    time.sleep(0.5)
    for d in sorted(os.listdir("/sys/class/input")):
        name = "/sys/class/input/%s/device/name" % d
        if d.startswith("event") and os.path.exists(name) and open(name).read().strip() == "Microsoft X-Box 360 pad":
            print("pad: %s %s" % (d, open("/sys/class/input/%s/dev" % d).read().strip()), flush=True)
    try:
        time.sleep(wait)
        for step in argv:
            what, secs = step.split(":")
            secs = float(secs)
            if what == "wait":
                time.sleep(secs); continue
            if what in HAT:
                code, val = HAT[what]
                emit(fd, EV_ABS, code, val); emit(fd, EV_SYN, 0, 0); time.sleep(secs)
                emit(fd, EV_ABS, code, 0); emit(fd, EV_SYN, 0, 0)
            else:
                emit(fd, EV_KEY, BUTTONS[what], 1); emit(fd, EV_SYN, 0, 0); time.sleep(secs)
                emit(fd, EV_KEY, BUTTONS[what], 0); emit(fd, EV_SYN, 0, 0)
            print("pad: %s %.2f s" % (what, secs), flush=True)
            time.sleep(0.3)
    finally:
        fcntl.ioctl(fd, UI_DEV_DESTROY)
        os.close(fd)


if __name__ == "__main__":
    main(sys.argv[1:])

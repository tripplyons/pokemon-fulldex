#include <cstdio>

// touchpad.h uses the controller indices defined in main.cpp.
enum
{
    PAD_A, PAD_B, PAD_X, PAD_Y, PAD_BACK, PAD_GUIDE, PAD_START, PAD_LS, PAD_RS, PAD_LB, PAD_RB,
    PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_COUNT
};

#include "touchpad.h"

#define CHECK(condition) do { if (!(condition)) { fprintf(stderr, "Failed: %s\n", #condition); return 1; } } while (0)

int main(int, char**)
{
    TouchPad pad;
    pad.Layout(1280, 720);
    // Sacred Gold's "Continue Box operations?" prompt and the overlapping X button.
    CHECK(pad.Down(1, 1178, 509) == TouchPad::SCREEN);
    CHECK(pad.Down(2, 1129, 500) == PAD_X);
    CHECK(pad.Down(3, 1110, 474) == PAD_X); // "See ya!" still overlaps visible X.

    for (auto& b : pad.buttons)
    {
        if (b.w > 0) continue;
        CHECK(pad.HitButton(b.x + b.r - 1, b.y) == b.pad); // Outer rim beyond the 90% fill.
        CHECK(pad.HitButton(b.x + b.r + 1, b.y) == TouchPad::NONE);
        b.hidden = true;
        CHECK(pad.HitButton(b.x, b.y) == TouchPad::NONE);
        b.hidden = false;
    }
    // Exact diagonal boundary with a resized control.
    auto& a = pad.buttons.front();
    a.x = a.y = 300;
    a.r = 25;
    CHECK(pad.HitButton(315, 320) == PAD_A);
    CHECK(pad.HitButton(315, 321) == TouchPad::NONE);
    return 0;
}

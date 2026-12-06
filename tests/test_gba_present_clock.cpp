#include "../gba/frontend/present_clock.h"
#include <cassert>
#include <cmath>
#include <iostream>

int main()
{
    PresentClock clock;
    for (int frame = 0; frame < 11; ++frame) assert(!clock.Observe(0.0001));
    assert(clock.Observe(0.0001));
    // A driver returning at once must not produce 500 presentations/second, and a sleep
    // that overshoots by a millisecond must not slow the pictures below 60 (#271).
    double now = 0;
    for (int frame = 0; frame < 600; ++frame)
    {
        now += frame % 2 ? 0.002 : 0.003;  // the work
        now += clock.Until(now) + 0.001;   // the wait, a millisecond long
    }
    assert(std::abs(now - 10.0) < 0.02);
    // A late picture is not waited for again, and the schedule catches up to it.
    PresentClock late;
    late.Observe(0); for (int i = 0; i < 12; ++i) late.Observe(0);
    double t = 0;
    late.Until(t);
    t += 0.025;                            // a 60th and a half of work
    assert(late.Until(t) < 0.0084 + 1e-9); // the next due a 60th after the one before
    t += 0.5;                              // a stall
    assert(late.Until(t) > 0.0166 && late.Until(t + 0.0167) >= 0); // started again from then
    PresentClock blocking;
    for (int frame = 0; frame < 600; ++frame)
    {
        assert(!blocking.Observe(1.0 / 240));
        assert(blocking.Until(frame / 240.0) == 0); // working high-refresh vsync keeps its rate
    }
    PresentClock mixed;
    for (int frame = 0; frame < 600; ++frame)
        assert(!mixed.Observe(frame % 8 ? 0.0001 : 0.004));
    std::cout << "Ignored vsync paced to a fixed 60 presentations; working vsync and slow frames preserved\n";
}

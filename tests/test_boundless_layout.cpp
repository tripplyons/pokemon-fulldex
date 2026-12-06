#include "../frontend/gen5strip.h"
#include <array>
#include <cassert>
#include <cmath>

int main()
{
    std::array<uint32_t, 256*192> top{}, bottom{};
    std::array<uint8_t, 256*192> flags{};
    bottom[64*256+40] = 0x774422; // the target panel is not blank
    for (int y : {74,120}) for (int x : {40,216}) flags[y*256+x] = LAYER_BG1;
    ScreenImage screens[2] = { {top.data(), nullptr}, {bottom.data(), flags.data()} };
    for (float right : {256.f, 128.f + 192.f*16/9/2})
    {
        Scene stock, fixed, unrecognised;
        Gen5Strip::Black2(stock, right, screens, true, {});
        assert(stock.items.size() == 1);
        // Simulate one layer sample changing while the target poll is still active.
        flags[74*256+40] = LAYER_OBJ;
        Gen5Strip::Black2(unrecognised, right, screens, true, {});
        assert(unrecognised.items.empty());
        Gen5Strip::Black2(fixed, right, screens, true, {}, true, true);
        assert(fixed.items.size() == stock.items.size());
        const Element& a=stock.items[0]; const Element& b=fixed.items[0];
        assert(a.dx==b.dx && a.dy==b.dy && a.scale==b.scale && a.sx==b.sx && a.sy==b.sy && a.sw==b.sw && a.sh==b.sh);
        assert(b.sw==256 && b.sh==96 && b.scale>=0.36f);
        int tx=-1,ty=-1;
        assert(MergedTouch(fixed,b.dx+b.scale*40.2f,b.dy+b.scale*10.2f,tx,ty));
        assert(tx==40 && ty==42);
        flags[74*256+40] = LAYER_BG1;
    }
}

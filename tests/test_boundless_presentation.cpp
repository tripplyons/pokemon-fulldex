#include "../frontend/boundless_presentation.h"
#include <array>
#include <cassert>

int main()
{
    using namespace BoundlessPresentation;
    LiveAudio audio;
    std::array<int16_t, 4800 * 2> batch;
    for (int i = 0; i < 4800; ++i) { batch[i*2] = (int16_t)i; batch[i*2+1] = (int16_t)-i; }
    assert(audio.Pull(batch.data(), 4800, 1.0/60, 48000) == 800);
    assert(batch[0] == 4000 && batch[1598] == 4799 && batch[1599] == -4799);
    batch.fill(1200);
    assert(audio.Pull(batch.data(), 4800, 1.0/60, 48000) == 800);
    assert(batch[0] < 4799 && batch[0] > 1200 && batch[192] == 1200);
    batch.fill(-1000); // even after an effect/music transition, use the new live batch
    assert(audio.Pull(batch.data(), 4800, 1.0/30, 48000) == 1600);
    assert(batch[192] == -1000);
    audio.Reset();
    batch.fill(9);
    assert(audio.Pull(batch.data(), 4800, 1.0/60, 48000) == 800 && batch[0] == 9);
}

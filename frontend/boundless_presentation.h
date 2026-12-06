#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace BoundlessPresentation
{
// Audio is taken from the live mix, not from a cloned sound processor that
// cannot receive later sound commands. Keep no backlog; join batch boundaries
// with a short ramp while keeping the retained samples at their original pitch.
struct LiveAudio
{
    int tail[2] = {};
    bool haveTail = false;
    double fraction = 0;
    void Reset() { haveTail = false; fraction = 0; }
    int Pull(int16_t* stereo, int count, double seconds, int rate)
    {
        if (count <= 0) return 0;
        fraction += seconds * rate;
        const int want = (int)fraction;
        fraction -= want;
        const int n = std::min(count, want);
        if (n <= 0) return 0;
        const int start = count - n, fade = std::min(n, std::max(1, rate / 500));
        for (int i = 0; i < n; ++i)
            for (int ch = 0; ch < 2; ++ch)
            {
                const int sample = stereo[(size_t)(start + i) * 2 + ch];
                stereo[(size_t)i * 2 + ch] = (int16_t)(haveTail && i < fade ?
                    (tail[ch] * (fade - 1 - i) + sample * (i + 1)) / fade : sample);
            }
        tail[0] = stereo[2*n-2]; tail[1] = stereo[2*n-1]; haveTail = true;
        return n;
    }
};
}

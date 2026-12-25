// ROM-free regression: build with C++17 and SDL2, then run with SDL_VIDEODRIVER=dummy.
// A plain rectangle with rounded corners (the summary view's backing) has to come out the same
// from the GPU compositor as from MergedCompose: the GPU one filled it square, over its outline.
// So has one with a shape (the shadow of the other trainer's balls), see-through and at sizes between whole pixels.
#include <cassert>
#include <cstdio>
#include "../frontend/gpucompose.h"

int main()
{
    assert(SDL_Init(SDL_INIT_VIDEO) == 0);
    std::vector<uint32_t> top(256 * 192, 0xFF000000), bottom(256 * 192, 0xFF000000);
    ScreenImage screens[2] = { { top.data(), nullptr }, { bottom.data(), nullptr } };
    for (float radius : { 3.0f, 8.0f, 0.0f })
    {
        Scene sc;
        Element back = FillRect(20, 20, 100, 60, 0x2040C0);
        back.border = true;
        back.borderColor = 0xF0E020;
        back.borderRadius = radius;
        if (radius == 0)
        {
            back = FillRect(20.3f, 20.6f, 100, 60, 0x303030);
            back.alpha = 90;
            back.shape = [](int x, int y) { return (x - 30) * (x - 30) + (y - 30) * (y - 30) < 600 || (x + y) % 7 == 0; };
            sc.items.push_back(FillRect(0, 0, 256, 192, 0x40E8D0));
        }
        sc.items.push_back(back);
        const int w = radius == 0 ? 1229 : 1024, h = 768;
        std::vector<uint32_t> cpu;
        MergedCompose(sc, screens, w, h, cpu, false, nullptr);
        SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
        assert(surface);
        SDL_Renderer* renderer = SDL_CreateSoftwareRenderer(surface);
        assert(renderer);
        long differing = 0;
        {
            GpuCompositor compositor(renderer);
            compositor.Draw(sc, screens, w, h, false, nullptr);
            SDL_RenderPresent(renderer);
            for (int y = 0; y < h; y++)
            {
                const auto* row = reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(surface->pixels) + y * surface->pitch);
                for (int x = 0; x < w; x++)

                    for (int b : { 0, 8, 16 }) // (a blend is rounded each in its own way)
                        if (std::abs((int)(row[x] >> b & 0xFF) - (int)(cpu[y * w + x] >> b & 0xFF)) > (radius == 0 ? 1 : 0)) differing++;
            }
        }
        printf("radius %g: %ld pixels differ\n", radius, differing);
        fflush(stdout); assert(differing == 0);
        SDL_DestroyRenderer(renderer);
        SDL_FreeSurface(surface);
    }
    SDL_Quit();
    puts("Rounded rectangles: both compositors agree.");
}

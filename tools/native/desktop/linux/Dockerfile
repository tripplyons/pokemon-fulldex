# Image for FullDex's native desktop kit on Linux (tools/native/desktop): builds the kit (libsim from source, SDL2
# static, libfdview from ntr_view.cpp) and the game with clang, and runs the game headless (Xvfb and Mesa's
# llvmpipe, OpenGL 4.5 core). Native to the image's platform (linux/arm64 or linux/amd64). Holds no game data.
#
#   docker build -t fulldex-native-linux -f tools/native/desktop/linux/Dockerfile tools/native/desktop/linux
#
# Driven automatically by: python3 tools/native/build.py --target linux-docker --rom /path/to/game.nds
FROM debian:trixie-slim
ENV DEBIAN_FRONTEND=noninteractive
# Build: clang (as on the Mac), meson, ninja, cmake; X11, GL and EGL headers for SDL2's static build (SDL loads the
# libraries at run time); ALSA and PulseAudio headers so the program has real sound drivers too.
RUN apt-get update && apt-get install -y --no-install-recommends \
        python3 ca-certificates curl xz-utils file git make cmake ninja-build meson pkg-config \
        clang libstdc++-14-dev binutils \
        libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxfixes-dev libxinerama-dev \
        libgl-dev libegl-dev libasound2-dev libpulse-dev \
    && rm -rf /var/lib/apt/lists/*
# Run: a virtual X display and Mesa's software OpenGL (llvmpipe)
RUN apt-get update && apt-get install -y --no-install-recommends \
        xvfb xauth libgl1 libglx-mesa0 libgl1-mesa-dri libegl1 libegl-mesa0 procps \
    && rm -rf /var/lib/apt/lists/*
COPY xvfb_run.sh /usr/local/bin/fdx-xvfb
RUN chmod +x /usr/local/bin/fdx-xvfb
ENV LIBGL_ALWAYS_SOFTWARE=1 GALLIUM_DRIVER=llvmpipe SDL_VIDEODRIVER=x11

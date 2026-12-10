# Image for FullDex's native DS games on Linux: builds them with the upstream Linux builder's kit and runs them
# headless (Xvfb and Mesa's software OpenGL). Shared by every game under tools/linux/native/; holds no game data.
#
# The upstream kit (FullDex Native Builder 1.9 for Linux, linux-kit/) is prebuilt for x86_64 only: zig, libsim and
# the other libntr archives. The image is therefore linux/amd64 and runs under emulation on an arm64 host.
#
#   docker build --platform linux/amd64 -t <name> -f tools/linux/native/Dockerfile tools/linux/native
# Build stage (added for the Platinum and HeartGold builds): the host is arm64 and the kit's zig is x86_64, and
# Python under qemu's amd64 emulation crashes at random (SIGSEGV in plat_gen's metang). This stage is native arm64
# with the official zig of the kit's version (0.17.1), which cross-compiles to the kit's x86_64-linux-gnu.2.31
# target with the kit's x86_64 archives; the build scripts take it with --zig /opt/zig/zig.
#
#   docker build --target build -t <name> -f tools/linux/native/Dockerfile tools/linux/native
FROM --platform=linux/arm64 debian:bookworm-slim AS build
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        python3 ca-certificates xz-utils curl \
    && rm -rf /var/lib/apt/lists/*
ARG ZIG_VERSION=0.17.1
RUN curl -fsSL "https://ziglang.org/download/${ZIG_VERSION}/zig-aarch64-linux-${ZIG_VERSION}.tar.xz" -o /tmp/zig.tar.xz \
    && mkdir -p /opt/zig && tar xJf /tmp/zig.tar.xz -C /opt/zig --strip-components=1 && rm /tmp/zig.tar.xz \
    && /opt/zig/zig version

# Run stage on box64 (added; the one to use on an arm64 host): the games are x86_64 (the kit's), and under qemu's
# amd64 emulation Mesa's llvmpipe runs at 0.1-1 frames a second. box64 (Debian trixie's) runs the x86_64 program
# with a JIT and uses the native arm64 SDL2, libGL and Mesa in its place, so only the game's own code is translated.
# Start a game as: run_headless.sh -d /game -- box64 /game/<program>   (the image sets the BOX64_ settings
# below). BOX64_DYNAREC_BIGBLOCK=0: with box64 0.3.4's default big blocks the JIT's code once died with SIGILL.
#
#   docker build --target run-box64 -t <name> -f tools/linux/native/Dockerfile tools/linux/native
FROM --platform=linux/arm64 debian:trixie-slim AS run-box64
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        box64 libsdl2-2.0-0 xvfb xauth libgl1 libglx-mesa0 libgl1-mesa-dri libegl1 mesa-utils \
        xdotool imagemagick netpbm procps \
    && rm -rf /var/lib/apt/lists/*
ENV BOX64_DYNAREC_BIGBLOCK=0 BOX64_NOBANNER=1
COPY run_headless.sh /usr/local/bin/run_headless.sh
RUN chmod +x /usr/local/bin/run_headless.sh

# Run stage (the default target):
FROM --platform=linux/amd64 debian:bookworm-slim AS run
ENV DEBIAN_FRONTEND=noninteractive
# Build: python3 (the builder's scripts), xz-utils and ca-certificates (the builder's tarball and the decomp download).
RUN apt-get update && apt-get install -y --no-install-recommends \
        python3 ca-certificates xz-utils \
    && rm -rf /var/lib/apt/lists/*
# Run: the system SDL2 the games link to, a virtual X display, Mesa's llvmpipe (OpenGL 4.5), and tools for input
# and screenshots (xdotool, ImageMagick, netpbm for the games' own .ppm shots).
RUN apt-get update && apt-get install -y --no-install-recommends \
        libsdl2-2.0-0 xvfb xauth libgl1 libglx-mesa0 libgl1-mesa-dri libegl1 mesa-utils \
        xdotool imagemagick netpbm procps \
    && rm -rf /var/lib/apt/lists/*
COPY run_headless.sh /usr/local/bin/run_headless.sh
RUN chmod +x /usr/local/bin/run_headless.sh
